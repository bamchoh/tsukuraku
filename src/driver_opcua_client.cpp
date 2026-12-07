// OPC UA client driver (open62541): nodes of another OPC UA server become tags.
//
// {
//   "type": "opcua_client",
//   "endpoint": "opc.tcp://192.168.0.20:4840",
//   "security": "sign_encrypt",        // default; "sign", or "none" (plaintext: warned)
//   "policy": "",                      // empty = the best one both sides have (e.g. Basic256Sha256), or a name / URI
//   "server_cert": "certs/plc.der",    // the server's certificate (DER / PEM), trusted; more in pki/trusted/
//   "verify": true,                    // check the server's certificate (false: warned, anybody can pretend to be it)
//   "cert_file": "", "key_file": "",   // this client's certificate; empty = pki/own/opcua_client.der (made once)
//   "application_uri": "urn:hml:opcua_client",     // must be the URI in cert_file
//   "username": "", "password": "",    // better in project.local.json (System > Driver)
//   "publish_ms": 500, "timeout_ms": 5000, "reconnect_ms": 1000, "status_tag": "plc_online",
//   "map": [ { "tag": "temp", "node": "ns=2;s=Temp" },
//            { "tag": "sp", "node": "nsu=urn:plc:vars;s=Setpoint", "access": "rw" } ]
// }
//
// Values come by subscription (data changes, sampled every publish_ms). A tag is written to the
// server only when its row says "access": "rw" (default "ro"); the value is converted to the
// node's data type and refused (logged) when it does not fit (an Int16 node and 40000, text for
// a number). The client runs on its own thread; after a lost connection everything is built
// again (session, subscription) after reconnect_ms, doubling up to 30 s.
//
// A server that does not answer within timeout_ms is a lost connection, also when TCP stays open
// (a server that hangs, a link that swallows the answers): the client asks the server's state
// every timeout_ms / 4 (100 ms .. 1 s), and a question - or a write, a read - without an answer
// after timeout_ms drops the session (link down: greyed, status tag 0); it is made again after
// reconnect_ms and the nodes are read before anything is written. A write that got no answer is
// NoAnswer (the server may hold it or not), never a refusal: only a Bad status the server gives
// about the value or the node (BadNotWritable, BadTypeMismatch, BadOutOfRange,
// BadUserAccessDenied, and a gateway's BadNoCommunication / BadTimeout for a device behind it that is
// away ...) is one (no_answer()); the connection stays. A lost session stays on the server for the
// session timeout this client asks for: 4 x timeout_ms, at least 10 s (make_client).
#include "driver.hpp"
#include "project.hpp"
#include "project_files.hpp"
#include "tag.hpp"
#include "util.hpp"

#if defined(HML_WITH_OPCUA)

#if defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include <open62541/client.h>
#include <open62541/client_config_default.h>
#include <open62541/client_highlevel.h>
#include <open62541/client_highlevel_async.h>
#include <open62541/client_subscriptions.h>
#include <open62541/plugin/create_certificate.h>
#include <open62541/plugin/pki_default.h>
#if defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <deque>
#include <filesystem>
#include <limits>
#include <mutex>
#include <thread>

namespace hml {
namespace {

namespace fs = std::filesystem;

// open62541's log into the runtime's log: warnings and errors (HML_OPCUA_LOG=info / debug: more,
// for finding out why a connection fails)
UA_LogLevel ua_log_level()
{
    static const UA_LogLevel lvl = [] {
        const char* e = std::getenv("HML_OPCUA_LOG");
        if(e && iequals(e, "debug")) return UA_LOGLEVEL_DEBUG;
        if(e && iequals(e, "info")) return UA_LOGLEVEL_INFO;
        return UA_LOGLEVEL_WARNING;
    }();
    return lvl;
}
// While this thread closes a session on purpose, what the server still answers to the requests
// that were waiting (a ServiceFault for each Publish: "Session no longer valid", "Request with
// unknown RequestId") is no news: a server that answers them, as the specification asks, filled
// the log with warnings at every shutdown. Errors are still shown.
thread_local bool t_closing = false;

void ua_log(void*, UA_LogLevel level, UA_LogCategory, const char* msg, va_list args)
{
    if(level < ua_log_level()) return;
    if(t_closing && level == UA_LOGLEVEL_WARNING && ua_log_level() == UA_LOGLEVEL_WARNING) return;
    char buf[512];
    std::vsnprintf(buf, sizeof(buf), msg, args);
    if(level >= UA_LOGLEVEL_ERROR) HML_ERROR("opcua client: %s", buf);
    else if(level >= UA_LOGLEVEL_WARNING) HML_WARN("opcua client: %s", buf);
    else HML_INFO("opcua client: %s", buf);
}
UA_Logger g_logger{ ua_log, nullptr, nullptr };

// A status that says the request or its answer did not get through - the channel, the session, a timeout - not what the
// server says about the value or the node: the server may have done it or not, and the connection is lost (the session
// is made again). Every other Bad status is the server's answer: a refusal.
// Asked ONLY about the status of a whole request (responseHeader.serviceResult: open62541 puts its own BadTimeout,
// BadConnectionClosed ... there too), never about the status of one node in the answer: a gateway server answers
// BadNoCommunication, BadCommunicationError, BadTimeout ... for a node whose device behind it is away (Tsukuraku's own
// opcua_server does) - the server answered, about that node: a refusal, and the session stays (review 5, Q4-3: the
// client dropped and made its session again at every write to such a node, greyed every tag and left a session each time).
bool no_answer(UA_StatusCode rc)
{
    switch(rc) {
        case UA_STATUSCODE_BADTIMEOUT:                     // (the client waited timeout_ms)
        case UA_STATUSCODE_BADREQUESTTIMEOUT:
        case UA_STATUSCODE_BADREQUESTINTERRUPTED:
        case UA_STATUSCODE_BADSECURECHANNELCLOSED:
        case UA_STATUSCODE_BADSECURECHANNELIDINVALID:
        case UA_STATUSCODE_BADSECURECHANNELTOKENUNKNOWN:
        case UA_STATUSCODE_BADCONNECTIONCLOSED:
        case UA_STATUSCODE_BADCONNECTIONREJECTED:
        case UA_STATUSCODE_BADNOTCONNECTED:
        case UA_STATUSCODE_BADSERVERNOTCONNECTED:
        case UA_STATUSCODE_BADDISCONNECT:
        case UA_STATUSCODE_BADCOMMUNICATIONERROR:
        case UA_STATUSCODE_BADNOCOMMUNICATION:
        case UA_STATUSCODE_BADTCPINTERNALERROR:
        case UA_STATUSCODE_BADSESSIONCLOSED:
        case UA_STATUSCODE_BADSESSIONIDINVALID:
        case UA_STATUSCODE_BADSESSIONNOTACTIVATED:
        case UA_STATUSCODE_BADSHUTDOWN:
        case UA_STATUSCODE_BADSERVERHALTED:
            return true;
        default:
            return false;
    }
}

// One attribute of one node (UA_Client_read*Attribute folds the status of the request and the node's into one code: a
// node's BadNoCommunication looked like a lost connection). Returns the status of the request (no_answer() is asked about
// it); the node's value and status are in *out.
UA_StatusCode read_attribute(UA_Client* c, const UA_NodeId& node, UA_AttributeId attr, UA_DataValue* out)
{
    UA_ReadValueId id;
    UA_ReadValueId_init(&id);
    id.nodeId = node;                                      // (a shallow copy: not cleared here)
    id.attributeId = attr;
    UA_ReadRequest req;
    UA_ReadRequest_init(&req);
    req.nodesToRead = &id;
    req.nodesToReadSize = 1;
    UA_ReadResponse resp = UA_Client_Service_read(c, req);
    UA_StatusCode rc = resp.responseHeader.serviceResult;
    if(rc == UA_STATUSCODE_GOOD && resp.resultsSize != 1) rc = UA_STATUSCODE_BADUNEXPECTEDERROR;      // (an answer, a wrong one)
    if(rc == UA_STATUSCODE_GOOD) { *out = resp.results[0]; UA_DataValue_init(&resp.results[0]); }
    UA_ReadResponse_clear(&resp);
    return rc;
}
// the status a node answered (no status: Good)
UA_StatusCode node_status(const UA_DataValue& dv) { return dv.hasStatus ? dv.status : UA_STATUSCODE_GOOD; }

// an encrypted private key would make open62541 ask for its password on stdin
UA_StatusCode no_key_password(UA_ClientConfig*, UA_ByteString*) { return UA_STATUSCODE_BADSECURITYCHECKSFAILED; }

struct Bytes {
    UA_ByteString b = UA_BYTESTRING_NULL;
    Bytes() = default;
    Bytes(const Bytes&) = delete;
    Bytes& operator=(const Bytes&) = delete;
    Bytes(Bytes&& o) noexcept : b(o.b) { o.b = UA_BYTESTRING_NULL; }
    ~Bytes() { UA_ByteString_clear(&b); }
    bool load(const std::string& path, std::string* err)
    {
        auto data = read_file(path, 1 << 20, err);
        if(!data) return false;
        UA_ByteString_clear(&b);
        if(UA_ByteString_allocBuffer(&b, data->size()) != UA_STATUSCODE_GOOD) return false;
        std::memcpy(b.data, data->data(), data->size());
        return true;
    }
};

enum class Security { None, Sign, SignEncrypt };

struct Item {
    Tag* tag = nullptr;
    std::string node_text;
    bool writable = false;
    bool readable = true;                // not "wo": its tag shows what is read (#483)
    UA_NodeId node = UA_NODEID_NULL;     // resolved at each connection
    const UA_DataType* type = nullptr;   // the node's data type (for writes)
    bool reported = false;               // a problem with the value was logged
};

struct Write { size_t item; Value value; };

class OpcUaClientDriver final : public Driver {
public:
    explicit OpcUaClientDriver(const json& cfg);
    ~OpcUaClientDriver() override { stop(); }
    bool writes_waiting() override { std::lock_guard<std::mutex> l(mu_); return !writes_.empty() || writing_; }
    bool ok() const { return ok_; }
    bool writes_tag(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable) return true; return false; }
    // (write_tag, step 4: driver.hpp) - the fit is encode's, as the send's, in the data type of the node (known once
    // the node was found on the server; before, the send answers: WriteResult::DoesNotFit)
    std::optional<WriteProblem> write_route(const Tag& t, const Value& v, std::string* why) const override
    {
        bool written = false;
        for(const auto& it : items_) {
            if(it.tag != &t || !it.writable) continue;
            written = true;
            const UA_DataType* type;
            { std::lock_guard<std::mutex> l(mu_); type = it.type; }      // (the driver's thread finds it at each connection)
            if(!type) continue;
            if(std::string misfit = encode(type, v, nullptr); !misfit.empty()) {
                if(why) *why = std::move(misfit);
                return WriteProblem::DoesNotFit;
            }
        }
        return written ? std::nullopt : std::optional<WriteProblem>(WriteProblem::NotWritable);
    }
    const char* type() const override { return "opcua_client"; }
    bool start() override;
    void stop() override;
    // (not in rounds - the subscription sends changes - but it says when the values of all its nodes were read on a
    // connection: read_all, then link_polled. Before, nothing is written and the values are greyed: driver.hpp)
    bool link_reports_reads() const override { return true; }

private:
    UA_Client* make_client();
    bool read_all(UA_Client* c);
    bool own_certificate(Bytes& cert, Bytes& key);
    bool session(UA_Client* c);
    bool resolve(UA_Client* c, Item& it);
    void on_value(size_t i, const UA_DataValue* v);
    // false: the write got no answer - the connection is lost (lost_)
    bool do_write(UA_Client* c, const Write& w);
    // the connection is lost on a status that is not the server's answer (no_answer): said, and true
    bool lost(UA_StatusCode rc, const char* what);
    // the question every probe_ms_ that says the server still answers (the subscription's publishes and the TCP
    // connection do not: a server that hangs keeps both open). False: no answer within timeout_ms.
    bool probe(UA_Client* c);
    static void probe_answer(UA_Client*, void* self, UA_UInt32, UA_StatusCode st, UA_DataValue*);
    static void on_state(UA_Client* c, UA_SecureChannelState ch, UA_SessionState ss, UA_StatusCode st);
    // A value in the data type of a node (the Variant to write: *out), or why the node does not hold it ("70000 does not
    // fit UInt16", a text for a number ...). ONE function for the question before the tag changes (write_route) and the
    // send (do_write): they cannot disagree. out: nullptr - only the question.
    struct Encoded {
        UA_Variant var;
        union { UA_Boolean b; UA_SByte i8; UA_Byte u8; UA_Int16 i16; UA_UInt16 u16; UA_Int32 i32; UA_UInt32 u32; UA_Int64 i64; UA_UInt64 u64; UA_Float f; UA_Double d; } u{};
        UA_String s = UA_STRING_NULL;
        Encoded() { UA_Variant_init(&var); }
        ~Encoded() { UA_String_clear(&s); }
        Encoded(const Encoded&) = delete;
        Encoded& operator=(const Encoded&) = delete;
    };
    static std::string encode(const UA_DataType* t, const Value& v, Encoded* out);
    void queue_write(size_t i, Tag& tag, const Value& v)       // UI thread
    {
        // (a value the node's type does not hold: write_tag asked write_route before the tag changed; who writes without
        // it - the heartbeat - gets the same encode's answer at the send, and the tag shows the server's value again)
        if(!accept_write(tag, v)) return;                      // (no connection: driver.hpp)
        std::lock_guard<std::mutex> l(mu_);
        if(writes_.size() >= 1000) { write_dropped(tag, v, true); return; }
        writes_.push_back({ i, v });
    }
    void set_online(bool on);
    void thread_main();
    static void data_change(UA_Client*, UA_UInt32, void*, UA_UInt32, void* ctx, UA_DataValue* v);

    std::string endpoint_, policy_, app_uri_, cert_file_, key_file_, user_, pass_;
    std::vector<std::string> trusted_;
    Security security_ = Security::SignEncrypt;
    bool verify_ = true;
    uint32_t publish_ms_ = 500, timeout_ms_ = 5000, reconnect_ms_ = 1000;
    Tag* status_tag_ = nullptr;
    std::vector<Item> items_;
    struct Ctx { OpcUaClientDriver* self; size_t index; };
    std::vector<Ctx> ctx_;

    std::thread thread_;
    std::atomic<bool> running_{ false };
    int online_ = -1;
    mutable std::mutex mu_;                                // (also Item::type: write_route asks it from the UI thread)
    std::deque<Write> writes_;
    bool writing_ = false;                                 // (mu_) writes taken from the queue are on their way
    bool ok_ = false;
    // (the driver's thread, for one session)
    bool lost_ = false;                                    // a request got no answer: the session is dropped, not closed
    bool probe_out_ = false, probe_failed_ = false;
    uint32_t probe_sent_ = 0, probe_done_ = 0, probe_ms_ = 1000;
    UA_SecureChannelState ch_prev_ = UA_SECURECHANNELSTATE_CLOSED;
    bool ch_opened_ = false;                               // the channel was open since it came last
    int early_drops_ = 0;                                  // the channel went before it was open (on_state)
};

// a certificate or key file of the project: inside its folder, or "" and an error (project_files.hpp)
std::string resolve_path(const std::string& p, const char* what) { return project_file_path(p, project().info().dir, what); }

OpcUaClientDriver::OpcUaClientDriver(const json& cfg)
{
    link_set(false);
    endpoint_ = jstr(cfg, "endpoint", "");
    if(endpoint_.rfind("opc.tcp://", 0) != 0) { HML_ERROR("opcua_client: \"endpoint\" must be opc.tcp://host:port (is '%s')", endpoint_.c_str()); return; }
    const std::string sec = jstr(cfg, "security", "sign_encrypt");
    if(iequals(sec, "none")) security_ = Security::None;
    else if(iequals(sec, "sign")) security_ = Security::Sign;
    else if(iequals(sec, "sign_encrypt") || iequals(sec, "signandencrypt")) security_ = Security::SignEncrypt;
    else { HML_ERROR("opcua_client: security '%s' (none, sign, sign_encrypt)", sec.c_str()); return; }
    policy_ = jstr(cfg, "policy", "");
    if(!policy_.empty() && policy_.find("://") == std::string::npos) policy_ = "http://opcfoundation.org/UA/SecurityPolicy#" + policy_;
    verify_ = jbool(cfg, "verify", true);
    app_uri_ = jstr(cfg, "application_uri", "urn:hml:opcua_client");
    cert_file_ = jstr(cfg, "cert_file", "");
    key_file_ = jstr(cfg, "key_file", "");
    if(cert_file_.empty() != key_file_.empty()) { HML_ERROR("opcua_client: cert_file and key_file go together"); return; }
    if(!cert_file_.empty()) {
        cert_file_ = resolve_path(cert_file_, "opcua_client: cert_file");
        key_file_ = resolve_path(key_file_, "opcua_client: key_file");
        if(cert_file_.empty() || key_file_.empty()) return;                 // (a file that was refused: not another certificate in its place)
    }
    user_ = jstr(cfg, "username", "");
    pass_ = jstr(cfg, "password", "");
    publish_ms_ = static_cast<uint32_t>(driver_number(cfg, "opcua_client", "publish_ms", 500));
    timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, "opcua_client", "timeout_ms", 5000));
    reconnect_ms_ = static_cast<uint32_t>(driver_number(cfg, "opcua_client", "reconnect_ms", 1000));
    probe_ms_ = std::clamp<uint32_t>(timeout_ms_ / 4, 100, 1000);
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        status_tag_ = tags().find(*st);
        if(!status_tag_) HML_WARN("opcua_client: unknown status_tag '%s'", st->c_str());
        link_status_tag(status_tag_);
    }

    if(security_ == Security::None) {
        HML_WARN("opcua_client %s: no security (\"security\": \"none\"): values%s can be read and changed on the network",
                 endpoint_.c_str(), user_.empty() ? "" : ", user name and password");
    }
    else {
        // the certificates the server may show: server_cert (one or a list) and pki/trusted/*
        const json* sc = jget(cfg, "server_cert");
        auto trust = [this](const json& s) { if(s.is_string()) if(const std::string f = resolve_path(s.get<std::string>(), "opcua_client: server_cert"); !f.empty()) trusted_.push_back(f); };
        if(sc && sc->is_string()) trust(*sc);
        if(sc && sc->is_array()) for(const json& s : *sc) trust(s);
        std::error_code ec;
        const fs::path dir = fs::u8path(project().info().dir) / "pki" / "trusted";
        for(auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            if(it->is_regular_file(ec)) trusted_.push_back(it->path().generic_string());
        if(!verify_) HML_WARN("opcua_client %s: the server's certificate is not checked (\"verify\": false): anybody on the way can pretend to be the server", endpoint_.c_str());
        else if(trusted_.empty()) {
            HML_ERROR("opcua_client %s: no server certificate to trust (\"server_cert\", or a file in pki/trusted/); without one any server would be accepted", endpoint_.c_str());
            return;
        }
    }

    if(const json* map = jget(cfg, "map"); map && map->is_array()) {
        for(const json& row : *map) {
            Item it;
            const std::string tn = jstr(row, "tag", "");
            it.tag = tags().find(tn);
            if(!it.tag) { HML_WARN("opcua_client: unknown tag '%s'", tn.c_str()); continue; }
            it.node_text = jstr(row, "node", "");
            if(it.node_text.empty()) { HML_WARN("opcua_client: '%s' has no \"node\"", tn.c_str()); continue; }
            const std::string acc = map_access(row, "ro", "opcua_client", tn);
            it.writable = acc == "rw" || acc == "wo";
            it.readable = acc != "wo";
            items_.push_back(std::move(it));
        }
    }
    ok_ = true;
}

bool OpcUaClientDriver::start()
{
    ctx_.clear();
    for(size_t i = 0; i < items_.size(); i++) ctx_.push_back({ this, i });
    for(size_t i = 0; i < items_.size(); i++) {
        if(!items_[i].writable) continue;
        items_[i].tag->subscribe(SubGroup::Driver, [this, i](Tag& t, const Value& v, const void* src) {
            if(src == this) return;                        // (a value that came from the server)
            queue_write(i, t, v);
        }, true);
    }
    running_ = true;
    thread_ = std::thread([this] { thread_main(); });
    return true;
}

void OpcUaClientDriver::stop()
{
    if(!running_) return;
    running_ = false;
    if(thread_.joinable()) thread_.join();
}

void OpcUaClientDriver::set_online(bool on)
{
    link_set(on);
    if(!on) {
        // what was waiting to be written when the connection went is not sent when it is back - and said (write_dropped)
        std::deque<Write> lost;
        { std::lock_guard<std::mutex> l(mu_); lost.swap(writes_); }
        for(const Write& w : lost) write_dropped(*items_[w.item].tag, w.value);
    }
    if(online_ == (on ? 1 : 0)) return;
    if(on || online_ == 1) HML_INFO("opcua_client %s %s", endpoint_.c_str(), on ? "connected" : "disconnected");
    online_ = on ? 1 : 0;
    // (1: Driver::arm, once the map was read on this connection - a "PLC OK" lamp never lights for old values)
    if(status_tag_ && !on) status_tag_->set_number(0, this);
}

// This client's application certificate: cert_file / key_file, or one made at the first start and
// kept in pki/own/ (a deploy keeps pki/), so that the server can trust it once.
bool OpcUaClientDriver::own_certificate(Bytes& cert, Bytes& key)
{
    std::string err;
    std::string cf = cert_file_, kf = key_file_;
    if(cf.empty()) {
        const fs::path own = fs::u8path(project().info().dir) / "pki" / "own";
        cf = (own / "opcua_client.der").generic_string();
        kf = (own / "opcua_client.key").generic_string();
        std::error_code ec;
        if(!fs::exists(fs::u8path(cf), ec)) {
            HML_INFO("opcua_client: making this device's certificate (%s)", app_uri_.c_str());
            UA_String subject[] = { UA_STRING_STATIC("O=Tsukuraku"), UA_STRING_STATIC("CN=Tsukuraku OPC UA client") };
            const std::string san_uri = "URI:" + app_uri_;
            UA_String san[] = { UA_STRING(const_cast<char*>(san_uri.c_str())) };
            UA_KeyValueMap params = UA_KEYVALUEMAP_NULL;
            UA_UInt16 bits = 2048, days = 3650 * 2;
            UA_KeyValueMap_setScalar(&params, UA_QUALIFIEDNAME(0, const_cast<char*>("key-size-bits")), &bits, &UA_TYPES[UA_TYPES_UINT16]);
            UA_KeyValueMap_setScalar(&params, UA_QUALIFIEDNAME(0, const_cast<char*>("expires-in-days")), &days, &UA_TYPES[UA_TYPES_UINT16]);
            UA_ByteString k = UA_BYTESTRING_NULL, c = UA_BYTESTRING_NULL;
            UA_StatusCode rc = UA_CreateCertificate(&g_logger, subject, 2, san, 1, UA_CERTIFICATEFORMAT_DER, &params, &k, &c);
            UA_KeyValueMap_clear(&params);
            if(rc != UA_STATUSCODE_GOOD) { HML_ERROR("opcua_client: cannot make a certificate: %s", UA_StatusCode_name(rc)); return false; }
            const bool saved = write_file_atomic(cf, std::string(reinterpret_cast<char*>(c.data), c.length), &err)
                            && write_file_atomic(kf, std::string(reinterpret_cast<char*>(k.data), k.length), &err);
            UA_ByteString_clear(&c);
            UA_ByteString_memZero(&k);
            UA_ByteString_clear(&k);
            if(!saved) { HML_ERROR("opcua_client: cannot save the certificate: %s", err.c_str()); return false; }
            HML_INFO("opcua_client: certificate saved to %s; the server has to trust it", cf.c_str());
        }
    }
    if(!cert.load(cf, &err) || !key.load(kf, &err)) { HML_ERROR("opcua_client: %s", err.c_str()); return false; }
    return true;
}

UA_Client* OpcUaClientDriver::make_client()
{
    // the configuration first, then the client from it (the event loop takes the logger then)
    UA_ClientConfig config;
    std::memset(&config, 0, sizeof(config));
    UA_ClientConfig* cc = &config;
    cc->logging = &g_logger;
    cc->privateKeyPasswordCallback = no_key_password;
    UA_StatusCode rc;
    if(security_ == Security::None) {
        rc = UA_ClientConfig_setDefault(cc);
        cc->securityMode = UA_MESSAGESECURITYMODE_NONE;
        cc->securityPolicyUri = UA_STRING_ALLOC("http://opcfoundation.org/UA/SecurityPolicy#None");
    }
    else {
        Bytes cert, key;
        if(!own_certificate(cert, key)) { UA_ClientConfig_clear(cc); return nullptr; }
        std::vector<Bytes> trust;
        for(const std::string& t : trusted_) {
            Bytes b;
            std::string err;
            if(!b.load(t, &err)) { HML_WARN("opcua_client: trusted certificate: %s", err.c_str()); continue; }
            trust.push_back(std::move(b));
        }
        if(verify_ && trust.empty()) { HML_ERROR("opcua_client: none of the trusted server certificates could be read"); UA_ClientConfig_clear(cc); return nullptr; }
        std::vector<UA_ByteString> list;
        for(auto& b : trust) list.push_back(b.b);
        rc = UA_ClientConfig_setDefaultEncryption(cc, cert.b, key.b, verify_ ? list.data() : nullptr, verify_ ? list.size() : 0, nullptr, 0);
        if(!verify_) {
            cc->certificateVerification.clear(&cc->certificateVerification);
            UA_CertificateVerification_AcceptAll(&cc->certificateVerification);
        }
        cc->securityMode = security_ == Security::Sign ? UA_MESSAGESECURITYMODE_SIGN : UA_MESSAGESECURITYMODE_SIGNANDENCRYPT;
        if(!policy_.empty()) cc->securityPolicyUri = UA_STRING_ALLOC(policy_.c_str());
    }
    if(rc != UA_STATUSCODE_GOOD) { HML_ERROR("opcua_client: configuration: %s", UA_StatusCode_name(rc)); UA_ClientConfig_clear(cc); return nullptr; }
    UA_String_clear(&cc->clientDescription.applicationUri);
    cc->clientDescription.applicationUri = UA_STRING_ALLOC(app_uri_.c_str());
    UA_LocalizedText_clear(&cc->clientDescription.applicationName);
    cc->clientDescription.applicationName = UA_LOCALIZEDTEXT_ALLOC("en-US", "Tsukuraku Runtime");
    if(!user_.empty()) UA_ClientConfig_setAuthenticationUsername(cc, user_.c_str(), pass_.c_str());
    cc->timeout = timeout_ms_;
    // How long the server keeps this session when the client is gone (open62541's default asks 20 min). Each lost
    // connection leaves its session there until then - the channel is gone, the server cannot know - and a new one is
    // made: Tsukuraku's opcua_server takes 20, so 20 losses within 20 min shut out every client (review 5, Q4-2). A
    // session that is alive never gets near it: the client asks the server's state every timeout_ms / 4 (1 s at most,
    // probe) and gives the session up after timeout_ms without an answer - 4 x timeout_ms, at least 10 s, is well above
    // the longest quiet time of a live session. (The server may revise it; open62541 grants anything up to its maximum.)
    cc->requestedSessionTimeout = static_cast<UA_UInt32>(std::min<uint64_t>(std::max<uint64_t>(10000, 4ull * timeout_ms_), 0xFFFFFFFFull));
    cc->clientContext = this;
    cc->stateCallback = on_state;
    // (noReconnect stays off: open62541 also uses its reconnect to move from the None channel it
    // finds the endpoints with to the secure one. A lost session is handled in session().)
    UA_Client* c = UA_Client_newWithConfig(cc);
    if(!c) { HML_ERROR("opcua_client: cannot create the client"); UA_ClientConfig_clear(cc); }
    return c;
}

bool OpcUaClientDriver::resolve(UA_Client* c, Item& it)
{
    UA_NodeId_clear(&it.node);
    { std::lock_guard<std::mutex> l(mu_); it.type = nullptr; }
    UA_StatusCode rc;
    if(it.node_text.rfind("nsu=", 0) == 0) {
        UA_ExpandedNodeId en;
        rc = UA_ExpandedNodeId_parse(&en, UA_STRING(const_cast<char*>(it.node_text.c_str())));
        if(rc != UA_STATUSCODE_GOOD) { HML_WARN("opcua_client: '%s' is not a node id", it.node_text.c_str()); return false; }
        UA_UInt16 ns = 0;
        rc = UA_Client_NamespaceGetIndex(c, &en.namespaceUri, &ns);
        if(rc != UA_STATUSCODE_GOOD && lost(rc, "finding the namespaces")) { UA_ExpandedNodeId_clear(&en); return false; }
        if(rc != UA_STATUSCODE_GOOD) { HML_WARN("opcua_client: the server has no namespace for '%s'", it.node_text.c_str()); UA_ExpandedNodeId_clear(&en); return false; }
        UA_NodeId_copy(&en.nodeId, &it.node);
        it.node.namespaceIndex = ns;
        UA_ExpandedNodeId_clear(&en);
    }
    else {
        rc = UA_NodeId_parse(&it.node, UA_STRING(const_cast<char*>(it.node_text.c_str())));
        if(rc != UA_STATUSCODE_GOOD) { HML_WARN("opcua_client: '%s' is not a node id", it.node_text.c_str()); return false; }
    }
    if(it.writable) {
        UA_DataValue dv;
        UA_DataValue_init(&dv);
        rc = read_attribute(c, it.node, UA_ATTRIBUTEID_DATATYPE, &dv);
        if(rc != UA_STATUSCODE_GOOD && lost(rc, "reading the data type of a node")) { UA_DataValue_clear(&dv); return false; }
        if(rc == UA_STATUSCODE_GOOD) rc = node_status(dv);                  // (the node's answer: no type, the connection stays)
        if(rc == UA_STATUSCODE_GOOD && !UA_Variant_hasScalarType(&dv.value, &UA_TYPES[UA_TYPES_NODEID])) rc = UA_STATUSCODE_BADUNEXPECTEDERROR;
        if(UA_StatusCode_isBad(rc)) { HML_WARN("opcua_client: '%s': %s", it.node_text.c_str(), UA_StatusCode_name(rc)); UA_DataValue_clear(&dv); return false; }
        const UA_DataType* type = UA_findDataType(static_cast<const UA_NodeId*>(dv.value.data));
        { std::lock_guard<std::mutex> l(mu_); it.type = type; }
        UA_DataValue_clear(&dv);
        // (the heartbeat on a Boolean node: it would never change - driver.hpp heartbeat_on_bit)
        if(it.tag == heartbeat_tag() && it.type == &UA_TYPES[UA_TYPES_BOOLEAN]) heartbeat_on_bit();
    }
    return true;
}

void OpcUaClientDriver::data_change(UA_Client*, UA_UInt32, void*, UA_UInt32, void* ctx, UA_DataValue* v)
{
    auto* c = static_cast<Ctx*>(ctx);
    c->self->on_value(c->index, v);
}

void OpcUaClientDriver::on_value(size_t i, const UA_DataValue* dv)
{
    Item& it = items_[i];
    auto report = [&](const std::string& why) {
        if(!it.reported) HML_WARN("opcua_client: '%s' -> %s: %s", it.node_text.c_str(), it.tag->name().c_str(), why.c_str());
        it.reported = true;
        // what the tag shows is not what the server holds (a bad status, a value that is none): greyed, its alarm
        // "not checked" (comm_watch.hpp) - it kept the last value, shown as good; taken back by the next value
        it.tag->set_device_refused(true);
    };
    if(dv->hasStatus && UA_StatusCode_isBad(dv->status)) { report(UA_StatusCode_name(dv->status)); return; }
    if(!dv->hasValue || !UA_Variant_isScalar(&dv->value)) { report("not a single value (arrays are not supported)"); return; }
    const UA_Variant& v = dv->value;
    const void* d = v.data;
    double n = 0;
    bool num = true;
    switch(v.type->typeKind) {
        case UA_DATATYPEKIND_BOOLEAN: n = *static_cast<const UA_Boolean*>(d) ? 1 : 0; break;
        case UA_DATATYPEKIND_SBYTE:  n = *static_cast<const UA_SByte*>(d); break;
        case UA_DATATYPEKIND_BYTE:   n = *static_cast<const UA_Byte*>(d); break;
        case UA_DATATYPEKIND_INT16:  n = *static_cast<const UA_Int16*>(d); break;
        case UA_DATATYPEKIND_UINT16: n = *static_cast<const UA_UInt16*>(d); break;
        case UA_DATATYPEKIND_INT32:  n = *static_cast<const UA_Int32*>(d); break;
        case UA_DATATYPEKIND_UINT32: n = *static_cast<const UA_UInt32*>(d); break;
        case UA_DATATYPEKIND_INT64:  n = static_cast<double>(*static_cast<const UA_Int64*>(d)); break;
        case UA_DATATYPEKIND_UINT64: n = static_cast<double>(*static_cast<const UA_UInt64*>(d)); break;
        case UA_DATATYPEKIND_FLOAT:  n = float32_number(*static_cast<const UA_Float*>(d)); break;
        case UA_DATATYPEKIND_DOUBLE: n = *static_cast<const UA_Double*>(d); break;
        case UA_DATATYPEKIND_ENUM:   n = *static_cast<const UA_Int32*>(d); break;
        default: num = false;
    }
    std::string text;
    if(!num) {
        if(v.type == &UA_TYPES[UA_TYPES_STRING]) { auto* s = static_cast<const UA_String*>(d); text.assign(reinterpret_cast<const char*>(s->data), s->length); }
        else if(v.type == &UA_TYPES[UA_TYPES_LOCALIZEDTEXT]) { auto* s = static_cast<const UA_LocalizedText*>(d); text.assign(reinterpret_cast<const char*>(s->text.data), s->text.length); }
        else { report(std::string("data type ") + v.type->typeName + " is not supported"); return; }
    }
    it.reported = false;
    if(it.tag->type() == TagType::String) it.tag->set_from_device(Value::string(num ? Value::number(n).format() : text), this);
    else if(num) it.tag->set_from_device(Value::number(n), this);
    else if(auto p = Value::parse(it.tag->type(), text)) it.tag->set_from_device(*p, this);
    else report("'" + text + "' is not a number");
}

std::string OpcUaClientDriver::encode(const UA_DataType* t, const Value& v, Encoded* out)
{
    const double n = v.num;
    std::string why;
    auto in_range = [&](double lo, double hi) {
        if(v.is_string() || !std::isfinite(n) || n < lo || n > hi || n != std::floor(n)) { why = (v.is_string() ? "'" + v.str + "'" : v.format()) + " does not fit " + t->typeName; return false; }
        return true;
    };
    Encoded scratch;
    Encoded& e = out ? *out : scratch;
    auto put = [&](void* p) { if(out) UA_Variant_setScalar(&e.var, p, t); };
    if(!t) return "unknown data type";
    switch(t->typeKind) {
        case UA_DATATYPEKIND_BOOLEAN: if(v.is_string()) why = "text for a Boolean"; else { e.u.b = n != 0; put(&e.u.b); } break;
        case UA_DATATYPEKIND_SBYTE:  if(in_range(-128, 127)) { e.u.i8 = static_cast<UA_SByte>(n); put(&e.u.i8); } break;
        case UA_DATATYPEKIND_BYTE:   if(in_range(0, 255)) { e.u.u8 = static_cast<UA_Byte>(n); put(&e.u.u8); } break;
        case UA_DATATYPEKIND_INT16:  if(in_range(-32768, 32767)) { e.u.i16 = static_cast<UA_Int16>(n); put(&e.u.i16); } break;
        case UA_DATATYPEKIND_UINT16: if(in_range(0, 65535)) { e.u.u16 = static_cast<UA_UInt16>(n); put(&e.u.u16); } break;
        case UA_DATATYPEKIND_INT32:  if(in_range(-2147483648.0, 2147483647.0)) { e.u.i32 = static_cast<UA_Int32>(n); put(&e.u.i32); } break;
        case UA_DATATYPEKIND_UINT32: if(in_range(0, 4294967295.0)) { e.u.u32 = static_cast<UA_UInt32>(n); put(&e.u.u32); } break;
        case UA_DATATYPEKIND_INT64:  if(in_range(-9.2e18, 9.2e18)) { e.u.i64 = static_cast<UA_Int64>(n); put(&e.u.i64); } break;
        case UA_DATATYPEKIND_UINT64: if(in_range(0, 1.8e19)) { e.u.u64 = static_cast<UA_UInt64>(n); put(&e.u.u64); } break;
        case UA_DATATYPEKIND_FLOAT:
            if(v.is_string() || !std::isfinite(n) || std::fabs(n) > std::numeric_limits<float>::max()) why = v.format() + " does not fit Float";
            else { e.u.f = static_cast<UA_Float>(n); put(&e.u.f); }
            break;
        case UA_DATATYPEKIND_DOUBLE: if(v.is_string()) why = "text for a Double"; else { e.u.d = n; put(&e.u.d); } break;
        case UA_DATATYPEKIND_STRING:
            if(out) {
                const std::string text = v.is_string() ? v.str : v.format();
                const UA_String view = UA_STRING(const_cast<char*>(text.c_str()));
                UA_String_copy(&view, &e.s);
                put(&e.s);
            }
            break;
        default: why = std::string("data type ") + t->typeName + " cannot be written";
    }
    return why;
}

bool OpcUaClientDriver::do_write(UA_Client* c, const Write& w)
{
    Item& it = items_[w.item];
    const UA_DataType* t;
    { std::lock_guard<std::mutex> l(mu_); t = it.type; }
    Encoded e;
    std::string why = encode(t, w.value, &e);
    const bool misfit = !why.empty();
    bool unanswered = false;
    if(why.empty()) {
        UA_WriteValue wv;
        UA_WriteValue_init(&wv);
        wv.nodeId = it.node;                                 // (shallow copies: not cleared here)
        wv.attributeId = UA_ATTRIBUTEID_VALUE;
        wv.value.value = e.var;
        wv.value.hasValue = true;
        UA_WriteRequest req;
        UA_WriteRequest_init(&req);
        req.nodesToWrite = &wv;
        req.nodesToWriteSize = 1;
        UA_WriteResponse resp = UA_Client_Service_write(c, req);
        const UA_StatusCode service = resp.responseHeader.serviceResult;
        const UA_StatusCode rc = service != UA_STATUSCODE_GOOD ? service : resp.resultsSize == 1 ? resp.results[0] : UA_STATUSCODE_BADUNEXPECTEDERROR;
        UA_WriteResponse_clear(&resp);
        if(rc != UA_STATUSCODE_GOOD) {
            UA_SecureChannelState ch;
            UA_SessionState ss;
            UA_Client_getState(c, &ch, &ss, nullptr);
            // no answer within timeout_ms, the channel or the session went (BadTimeout, BadSecureChannelClosed ...): the
            // server may have taken the value or not - not a refusal (review 5, Q3-4: a server that answered late had
            // it, and the HMI said "not written" and showed the value that was not sent as the server's). Only the
            // request's status says so: the node's (results[0]) is the server's answer about the node - a gateway's
            // BadNoCommunication for a device that is away is a refusal of this write (Q4-3; as 0.10.0)
            unanswered = no_answer(service) || ss != UA_SESSIONSTATE_ACTIVATED;
            why = unanswered ? std::string("no answer (") + UA_StatusCode_name(rc) + ")" : std::string("the server answered ") + UA_StatusCode_name(rc);
            if(unanswered) lost_ = true;
        }
    }
    const bool quiet = heartbeat_quiet(*it.tag);              // (a heartbeat refused again: said once)
    // (a value the node's type does not hold: not sent - not the server's refusal; it was said as one, and the OFF of a
    // held button kept a lasting "refused by the device" sign: #452 BUG-3)
    write_done(*it.tag, w.value, why.empty() ? WriteResult::Sent : misfit ? WriteResult::DoesNotFit : unanswered ? WriteResult::NoAnswer : WriteResult::Refused,
               misfit ? "'" + it.node_text + "': " + why : std::string());
    if(misfit || (why.empty() && (!it.readable || it.tag == heartbeat_tag()))) return true;      // (a beat: nothing to show again)
    if(unanswered) {
        HML_WARN("opcua_client %s: %s -> '%s': %s - the server may hold it or not; the connection is made again", endpoint_.c_str(),
                 it.tag->name().c_str(), it.node_text.c_str(), why.c_str());
        return false;
    }
    if(!why.empty() && !quiet) HML_WARN("opcua_client: %s -> '%s' not written: %s", it.tag->name().c_str(), it.node_text.c_str(), why.c_str());
    // The value is read back - written or refused: the tag shows only what is read (#483), and the subscription sends
    // changes only - a write the server took without a change (it kept or limited the value) would leave a widget the
    // person moved at what was written (the read is "the read after the write": Tag::command)
    UA_DataValue dv;
    UA_DataValue_init(&dv);
    const UA_StatusCode rc = read_attribute(c, it.node, UA_ATTRIBUTEID_VALUE, &dv);
    // (a node that answers no good value - a gateway's BadNoCommunication - is left as the subscription shows it, as 0.10.0)
    if(rc == UA_STATUSCODE_GOOD && UA_StatusCode_isEqualTop(node_status(dv), UA_STATUSCODE_GOOD) && dv.hasValue) on_value(w.item, &dv);
    UA_DataValue_clear(&dv);
    return !(rc != UA_STATUSCODE_GOOD && lost(rc, "reading a value back"));
}

bool OpcUaClientDriver::lost(UA_StatusCode rc, const char* what)
{
    if(!no_answer(rc)) return false;
    if(!lost_) HML_WARN("opcua_client %s: %s: no answer (%s) - the connection is made again", endpoint_.c_str(), what, UA_StatusCode_name(rc));
    lost_ = true;
    return true;
}

void OpcUaClientDriver::probe_answer(UA_Client*, void* self, UA_UInt32, UA_StatusCode st, UA_DataValue*)
{
    auto* d = static_cast<OpcUaClientDriver*>(self);
    d->probe_out_ = false;
    d->probe_done_ = millis();
    if(no_answer(st)) d->probe_failed_ = true;               // (an answer about the node itself is an answer too)
}

bool OpcUaClientDriver::probe(UA_Client* c)
{
    const uint32_t now = millis();
    if(probe_failed_) return false;
    if(probe_out_) return now - probe_sent_ <= timeout_ms_;
    if(now - probe_done_ < probe_ms_) return true;
    UA_UInt32 id = 0;
    probe_sent_ = now;
    probe_out_ = UA_Client_readValueAttribute_async(c, UA_NODEID_NUMERIC(0, UA_NS0ID_SERVER_SERVERSTATUS_STATE), probe_answer, this, &id) == UA_STATUSCODE_GOOD;
    if(!probe_out_) probe_done_ = now;
    return true;
}

// The channel goes down before it was ever open (CONNECTED, HEL_SENT ... back to CONNECTING / CLOSED): a server - or
// something in between - that takes the TCP connection and closes it. open62541 connects again at once by itself, and
// that went on about 230 times a second within one try (review 5, Q3-10): session() counts it as a failed try. (A
// channel that was open and is closed on purpose - from the None channel that finds the endpoints to the secure one -
// is not one.)
void OpcUaClientDriver::on_state(UA_Client* c, UA_SecureChannelState ch, UA_SessionState, UA_StatusCode)
{
    auto* d = static_cast<OpcUaClientDriver*>(UA_Client_getContext(c));
    if(!d) return;
    auto down = [](UA_SecureChannelState s) { return s == UA_SECURECHANNELSTATE_CLOSED || s == UA_SECURECHANNELSTATE_CLOSING || s == UA_SECURECHANNELSTATE_CONNECTING; };
    if(ch == UA_SECURECHANNELSTATE_OPEN) d->ch_opened_ = true;
    if(down(ch) && !down(d->ch_prev_)) {
        if(!d->ch_opened_) d->early_drops_++;
        d->ch_opened_ = false;
    }
    d->ch_prev_ = ch;
}

// The Value of every node that was found, in one Read (open62541 sends it as one request): each goes to its tag as a
// value of the subscription does (on_value: a bad status greys the tag). False: no answer - the connection is lost.
bool OpcUaClientDriver::read_all(UA_Client* c)
{
    std::vector<UA_ReadValueId> ids;
    std::vector<size_t> which;
    for(size_t i = 0; i < items_.size(); i++) {
        if(UA_NodeId_isNull(&items_[i].node)) continue;
        UA_ReadValueId id;
        UA_ReadValueId_init(&id);
        id.nodeId = items_[i].node;                          // (a shallow copy: not cleared here)
        id.attributeId = UA_ATTRIBUTEID_VALUE;
        ids.push_back(id);
        which.push_back(i);
    }
    if(ids.empty()) return true;
    UA_ReadRequest req;
    UA_ReadRequest_init(&req);
    req.nodesToRead = ids.data();
    req.nodesToReadSize = ids.size();
    req.timestampsToReturn = UA_TIMESTAMPSTORETURN_SOURCE;
    UA_ReadResponse resp = UA_Client_Service_read(c, req);
    const UA_StatusCode rc = resp.responseHeader.serviceResult;
    const bool answered = rc == UA_STATUSCODE_GOOD && resp.resultsSize == ids.size();
    if(answered) for(size_t k = 0; k < which.size(); k++) on_value(which[k], &resp.results[k]);
    else if(!lost(rc, "reading the values after the connection came")) HML_WARN("opcua_client %s: reading the values after the connection came: %s", endpoint_.c_str(),
                  UA_StatusCode_name(rc != UA_STATUSCODE_GOOD ? rc : UA_STATUSCODE_BADUNEXPECTEDERROR));
    UA_ReadResponse_clear(&resp);
    return answered;
}

bool OpcUaClientDriver::session(UA_Client* c)
{
    lost_ = probe_out_ = probe_failed_ = ch_opened_ = false;
    early_drops_ = 0;
    ch_prev_ = UA_SECURECHANNELSTATE_CLOSED;
    UA_StatusCode rc = UA_Client_connectAsync(c, endpoint_.c_str());
    const uint32_t t0 = millis();
    UA_SecureChannelState ch;
    UA_SessionState ss;
    UA_StatusCode status = UA_STATUSCODE_GOOD;
    while(rc == UA_STATUSCODE_GOOD && running_) {
        UA_Client_run_iterate(c, 20);
        UA_Client_getState(c, &ch, &ss, &status);
        if(ss == UA_SESSIONSTATE_ACTIVATED) break;
        if(status != UA_STATUSCODE_GOOD) { rc = status; break; }
        if(early_drops_ > 0) { rc = UA_STATUSCODE_BADCONNECTIONCLOSED; break; }        // (taken and closed: on_state)
        if(millis() - t0 > timeout_ms_) { rc = UA_STATUSCODE_BADTIMEOUT; lost_ = true; break; }
    }
    if(!running_) return true;
    if(rc != UA_STATUSCODE_GOOD) { HML_WARN("opcua_client %s: cannot connect: %s", endpoint_.c_str(), UA_StatusCode_name(rc)); return false; }

    for(Item& it : items_) {
        if(!resolve(c, it) && !lost_) it.tag->set_device_refused(true);                // (no such node: no value)
        if(lost_ || !running_) return !running_;
    }
    UA_CreateSubscriptionRequest req = UA_CreateSubscriptionRequest_default();
    req.requestedPublishingInterval = publish_ms_;
    UA_CreateSubscriptionResponse resp = UA_Client_Subscriptions_create(c, req, nullptr, nullptr, nullptr);
    if(resp.responseHeader.serviceResult != UA_STATUSCODE_GOOD) {
        if(!lost(resp.responseHeader.serviceResult, "making the subscription"))
            HML_WARN("opcua_client %s: no subscription: %s", endpoint_.c_str(), UA_StatusCode_name(resp.responseHeader.serviceResult));
        return false;
    }
    const UA_UInt32 sub = resp.subscriptionId;
    for(size_t i = 0; i < items_.size(); i++) {
        if(UA_NodeId_isNull(&items_[i].node)) { items_[i].tag->set_device_refused(true); continue; }
        UA_MonitoredItemCreateRequest mr = UA_MonitoredItemCreateRequest_default(items_[i].node);
        mr.requestedParameters.samplingInterval = publish_ms_;
        // (the request's status and the node's apart, as in do_write: UA_Client_MonitoredItems_createDataChange folds them)
        UA_CreateMonitoredItemsRequest mreq;
        UA_CreateMonitoredItemsRequest_init(&mreq);
        mreq.subscriptionId = sub;
        mreq.timestampsToReturn = UA_TIMESTAMPSTORETURN_SOURCE;
        mreq.itemsToCreate = &mr;
        mreq.itemsToCreateSize = 1;
        void* context = &ctx_[i];
        UA_Client_DataChangeNotificationCallback callback = data_change;
        UA_Client_DeleteMonitoredItemCallback no_delete = nullptr;
        UA_CreateMonitoredItemsResponse mresp = UA_Client_MonitoredItems_createDataChanges(c, mreq, &context, &callback, &no_delete);
        const UA_StatusCode service = mresp.responseHeader.serviceResult;
        const UA_StatusCode rc_node = service != UA_STATUSCODE_GOOD ? service : mresp.resultsSize == 1 ? mresp.results[0].statusCode : UA_STATUSCODE_BADUNEXPECTEDERROR;
        UA_CreateMonitoredItemsResponse_clear(&mresp);
        if(service != UA_STATUSCODE_GOOD && lost(service, "watching a node")) return false;
        if(rc_node != UA_STATUSCODE_GOOD) {
            HML_WARN("opcua_client: '%s': %s", items_[i].node_text.c_str(), UA_StatusCode_name(rc_node));
            items_[i].tag->set_device_refused(true);
        }
    }
    set_online(true);
    // A reconnect is a start (driver.hpp): the values of all nodes are read once on this connection before anything is
    // written - the subscription's first data comes when the server publishes, node by node, and a node whose value
    // did not change since may come late. What the read gives is the server's now; the subscription goes on from it.
    if(!read_all(c)) return false;
    if(!running_) return true;
    link_polled();
    probe_done_ = millis();
    while(running_) {
        rc = UA_Client_run_iterate(c, 20);
        UA_Client_getState(c, &ch, &ss, &status);
        if(rc != UA_STATUSCODE_GOOD || ss != UA_SESSIONSTATE_ACTIVATED) {
            HML_WARN("opcua_client %s: connection lost: %s", endpoint_.c_str(), UA_StatusCode_name(rc != UA_STATUSCODE_GOOD ? rc : status));
            return false;
        }
        // a server that stopped answering while the TCP connection stays: lost (review 5, Q3-4 - the values were shown
        // as good, the status tag 1, for 13 s and more)
        if(!probe(c)) {
            HML_WARN("opcua_client %s: connection lost: the server did not answer within %u ms", endpoint_.c_str(), static_cast<unsigned>(timeout_ms_));
            lost_ = true;
            return false;
        }
        std::deque<Write> todo;
        { std::lock_guard<std::mutex> l(mu_); todo.swap(writes_); writing_ = !todo.empty(); }
        for(size_t k = 0; k < todo.size(); k++) {
            if(do_write(c, todo[k])) continue;
            // no answer: the connection is lost - what was still to be written is not sent (as the queue: set_online)
            for(size_t j = k + 1; j < todo.size(); j++) write_dropped(*items_[todo[j].item].tag, todo[j].value);
            { std::lock_guard<std::mutex> l(mu_); writing_ = false; }
            return false;
        }
        if(!todo.empty()) { std::lock_guard<std::mutex> l(mu_); writing_ = false; }
    }
    return true;
}

void OpcUaClientDriver::thread_main()
{
    uint32_t backoff = reconnect_ms_;
    while(running_) {
        UA_Client* c = make_client();
        bool clean = false, was_online = false;
        if(c) {
            clean = session(c);
            was_online = online_ == 1;
            if(!clean && running_) set_online(false);       // (at once: greyed, status tag 0 - the disconnect below takes a moment)
            t_closing = clean || !running_;                  // (not when the connection was lost: that is news)
            // a server that does not answer is not asked to close the session (that waited timeout_ms once more): the
            // channel is closed, the server drops the session when it times out
            if(lost_) UA_Client_disconnectSecureChannel(c);
            UA_Client_disconnect(c);
            UA_Client_delete(c);
            t_closing = false;
        }
        set_online(false);
        if(!running_ || clean) break;
        if(was_online) backoff = reconnect_ms_;
        for(uint32_t t = 0; t < backoff && running_; t += 50) sleep_ms(50);
        backoff = std::min<uint32_t>(backoff * 2, 30000);
    }
    set_online(false);
}

} // namespace

std::unique_ptr<Driver> make_opcua_client_driver(const json& cfg)
{
    auto d = std::make_unique<OpcUaClientDriver>(cfg);
    if(!d->ok()) return nullptr;
    return d;
}

} // namespace hml

#else

namespace hml {
std::unique_ptr<Driver> make_opcua_client_driver(const json&)
{
    HML_ERROR("opcua_client: this runtime was built without OPC UA (HML_OPCUA=OFF)");
    return nullptr;
}
} // namespace hml

#endif
