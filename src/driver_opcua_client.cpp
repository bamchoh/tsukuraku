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
// a number).
//
// The connection, the write queue and the back-off are FlowDriver's (driver_flow.hpp, #483): a lost connection is made
// again (session, subscription) after reconnect_ms, doubling up to 30 s, back to reconnect_ms once the nodes were read.
// This is the OPC UA part: open() = the session, the subscription and its monitored items; pump() = the client's event
// loop, which delivers the data changes; what each answer was:
//   a request's status (responseHeader.serviceResult) BadTimeout / BadRequestTimeout       NoAnswer: a new connection
//   a request's status of the channel, the connection, the session, the server, the subscription
//   (service_answer), or the session is not active any more                                Broken: a new connection
//   any other Bad status - of the request, or of one node in the answer                     Refused: that tag greyed;
//                                                     a write "refused by the device"; the connection stays
//   a value the node's data type does not hold                                            NotSent ("does not fit")
//
// The server is alive while it publishes: the subscription asks for a keep-alive at least every timeout_ms
// (maxKeepAliveCount = ceil(timeout_ms / publish_ms), at least 1), and the client has its own timer - nothing from the
// subscription (a data change, a keep-alive, a status change) for that long, one publishing interval and a little more
// (keepalive_deadline_ms) is
// a server that does not answer, also when TCP stays open (a server that hangs, a link that swallows the answers, a
// server that stops publishing but still answers reads - review 5, Q3-4 / Q4-4): the session is dropped (link down:
// greyed, status tag 0) without asking the server to close it. The nodes are "read" on a connection when every monitored
// item delivered its first notification (the server sends each one's value once it is made); only then is anything
// written. A write that got no answer is NoAnswer (the server may hold it or not), never a refusal. A lost session stays
// on the server for the session timeout this client asks for: 4 x timeout_ms, at least 10 s (make_client).
#include "driver_flow.hpp"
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
#include <open62541/client_subscriptions.h>
#include <open62541/plugin/create_certificate.h>
#include <open62541/plugin/pki_default.h>
#if defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <filesystem>
#include <limits>
#include <mutex>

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

// What the status of a whole request says (responseHeader.serviceResult: open62541 puts its own BadTimeout,
// BadConnectionClosed ... there too). NoAnswer: no answer within timeout_ms - the server may have done it or not. Broken:
// the channel, the connection, the session, the server or the subscription went - the request or its answer did not get
// through, or the server cannot go on with this session. Every other Bad status is the server's answer: a refusal.
// Asked ONLY about the status of a whole request, never about the status of one node in the answer: a gateway server
// answers BadNoCommunication, BadCommunicationError, BadTimeout ... for a node whose device behind it is away (Tsukuraku's
// own opcua_server does) - the server answered, about that node: a refusal, and the session stays (review 5, Q4-3: the
// client dropped and made its session again at every write to such a node, greyed every tag and left a session each time).
// session_active: the client's session is still ACTIVATED (not: Broken, whatever the status).
Answer service_answer(UA_StatusCode rc, bool session_active)
{
    const std::string name = UA_StatusCode_name(rc);
    switch(rc) {
        case UA_STATUSCODE_BADTIMEOUT:                     // (the client waited timeout_ms)
        case UA_STATUSCODE_BADREQUESTTIMEOUT:
            return Answer::no_answer(name);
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
        case UA_STATUSCODE_BADSUBSCRIPTIONIDINVALID:
        case UA_STATUSCODE_BADNOSUBSCRIPTION:
            return Answer::broken(name);
        default: break;
    }
    if(!session_active) return Answer::broken(rc == UA_STATUSCODE_GOOD ? std::string("the session is not active") : name);
    if(rc == UA_STATUSCODE_GOOD) return Answer::ok();
    return Answer::refused(name);
}

// One attribute of one node (UA_Client_read*Attribute folds the status of the request and the node's into one code: a
// node's BadNoCommunication looked like a lost connection). Returns the status of the request (service_answer is asked
// about it); the node's value and status are in *out.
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

// A scalar of a number type (a Boolean 0 / 1, an Enumeration its number): n. False: not a number type.
bool variant_number(const UA_Variant& v, double& n)
{
    const void* d = v.data;
    switch(v.type->typeKind) {
        case UA_DATATYPEKIND_BOOLEAN: n = *static_cast<const UA_Boolean*>(d) ? 1 : 0; return true;
        case UA_DATATYPEKIND_SBYTE:  n = *static_cast<const UA_SByte*>(d); return true;
        case UA_DATATYPEKIND_BYTE:   n = *static_cast<const UA_Byte*>(d); return true;
        case UA_DATATYPEKIND_INT16:  n = *static_cast<const UA_Int16*>(d); return true;
        case UA_DATATYPEKIND_UINT16: n = *static_cast<const UA_UInt16*>(d); return true;
        case UA_DATATYPEKIND_INT32:  n = *static_cast<const UA_Int32*>(d); return true;
        case UA_DATATYPEKIND_UINT32: n = *static_cast<const UA_UInt32*>(d); return true;
        case UA_DATATYPEKIND_INT64:  n = static_cast<double>(*static_cast<const UA_Int64*>(d)); return true;
        case UA_DATATYPEKIND_UINT64: n = static_cast<double>(*static_cast<const UA_UInt64*>(d)); return true;
        case UA_DATATYPEKIND_FLOAT:  n = float32_number(*static_cast<const UA_Float*>(d)); return true;
        case UA_DATATYPEKIND_DOUBLE: n = *static_cast<const UA_Double*>(d); return true;
        case UA_DATATYPEKIND_ENUM:   n = *static_cast<const UA_Int32*>(d); return true;
        default: return false;
    }
}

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
    // (the driver's thread, for one connection)
    bool monitored = false;              // its monitored item was made: its first notification is waited for
    bool first = false;                  // ... and came (or its value was read)
};

constexpr UA_UInt16 kPublishRequests = 2;          // Publish requests the server holds for this client (fewer if it says too many)
constexpr size_t kItemsPerCall = 50;                // monitored items made in one request

class OpcUaClientDriver final : public FlowDriver {
public:
    explicit OpcUaClientDriver(const json& cfg);
    ~OpcUaClientDriver() override { stop(); }      // (the thread calls this class's functions: ended while they are still its own)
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
            const UA_DataType* type = node_type(it);              // (the driver's thread finds it at each connection)
            if(!type) continue;
            if(std::string misfit = encode(type, v, nullptr); !misfit.empty()) {
                if(why) *why = std::move(misfit);
                return WriteProblem::DoesNotFit;
            }
        }
        return written ? std::nullopt : std::optional<WriteProblem>(WriteProblem::NotWritable);
    }
    const char* type() const override { return "opcua_client"; }

private:
    // ---- FlowDriver
    std::string describe() const override { return endpoint_; }
    Answer open() override;
    void   close() override;
    size_t read_requests() const override { return 0; }
    Answer read(size_t) override { return Answer::ok(); }
    Source source() const override { return Source::Subscription; }
    Liveness liveness() const override { return Liveness::KeepAlive; }
    Answer pump(uint32_t wait_ms) override;
    bool   all_first_values() const override;
    uint32_t keepalive_deadline_ms() const override { return sub_id_ != 0 ? last_heard_ + window_ms_ + grace_ms_ : 0; }
    size_t write_rows() const override { return written_.size(); }
    Tag&   write_row_tag(size_t row) const override { return *items_[written_[row]].tag; }
    std::string misfit(size_t row, const Value& v) const override
    {
        const Item& it = items_[written_[row]];
        const UA_DataType* t = node_type(it);
        if(!t) return "";                                       // (not known yet: the send says)
        std::string why = encode(t, v, nullptr);
        if(why.empty()) return why;
        // (not sent: the tag shows what the server holds again - read once, as after a write: the subscription sends
        // changes only, and the server's value did not change)
        if(it.readable) { std::lock_guard<std::mutex> l(mu_); reread_.push_back(written_[row]); }
        return "'" + it.node_text + "': " + why;
    }
    Answer write(size_t row, const Value& v) override;
    Answer read_row(size_t row, double& value) override;
    Answer device(const DeviceRequest&, DeviceResult& rs) override { rs.error = "not supported"; return Answer::refused("not supported"); }

    UA_Client* make_client();
    bool own_certificate(Bytes& cert, Bytes& key);
    Answer connect_session();
    Answer resolve(Item& it);
    Answer subscribe();
    Answer read_missing();
    Answer read_values(const std::vector<size_t>& which, const char* what, bool first);
    void publish();
    void on_publish(const UA_PublishResponse& r);
    static void publish_answer(UA_Client*, void* self, UA_UInt32, void* response);
    void on_value(size_t i, const UA_DataValue* v);
    bool session_active() const;
    // the connection is lost: said by FlowDriver; a NoAnswer closes it without asking the server (close)
    Answer lost(Answer a) { if(a.kind == Outcome::NoAnswer) quiet_ = true; return a; }
    const UA_DataType* node_type(const Item& it) const { std::lock_guard<std::mutex> l(mu_); return it.type; }
    static void on_state(UA_Client* c, UA_SecureChannelState ch, UA_SessionState ss, UA_StatusCode st);
    // A value in the data type of a node (the Variant to write: *out), or why the node does not hold it ("70000 does not
    // fit UInt16", a text for a number ...). ONE function for the question before the tag changes (write_route, misfit)
    // and the send (write): they cannot disagree. out: nullptr - only the question.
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

    std::string endpoint_, policy_, app_uri_, cert_file_, key_file_, user_, pass_;
    std::vector<std::string> trusted_;
    Security security_ = Security::SignEncrypt;
    bool verify_ = true;
    uint32_t publish_ms_ = 500, timeout_ms_ = 5000;
    std::vector<Item> items_;
    std::vector<size_t> written_;                          // the rows of FlowDriver's write queue: the items that are written
    mutable std::mutex mu_;                                // (Item::type: write_route asks it from the UI thread; reread_)
    mutable std::vector<size_t> reread_;                   // (mu_) items whose value was not sent (misfit): read once
    bool ok_ = false;
    bool missing_said_ = false;                            // (read_missing: said once)

    // (the driver's thread, for one connection)
    UA_Client* client_ = nullptr;
    bool closing_ = false;                                 // close(): what open62541 still hands to publish_answer is not news
    bool quiet_ = false;                                   // no answer: the session is dropped, not closed (the server is not asked)
    Answer pending_;                                       // the connection was found lost in a callback or after a write: pump says so
    UA_UInt32 sub_id_ = 0;
    uint32_t last_heard_ = 0;                              // millis() of the last answer of the subscription
    uint32_t window_ms_ = 0, grace_ms_ = 0;               // the keep-alive window (publishing interval x (maxKeepAliveCount + 1)), and the time beyond it
    UA_UInt16 publish_out_ = 0, publish_max_ = kPublishRequests;
    std::vector<UA_SubscriptionAcknowledgement> acks_;
    bool read_missing_ = false;                            // a keep-alive came before every first notification: the rest is read
    UA_SecureChannelState ch_prev_ = UA_SECURECHANNELSTATE_CLOSED;
    bool ch_opened_ = false;                               // the channel was open since it came last
    int early_drops_ = 0;                                  // the channel went before it was open (on_state)
};

// a certificate or key file of the project: inside its folder, or "" and an error (project_files.hpp)
std::string resolve_path(const std::string& p, const char* what) { return project_file_path(p, project().info().dir, what); }

OpcUaClientDriver::OpcUaClientDriver(const json& cfg)
{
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
    publish_ms_ = std::max<uint32_t>(1, static_cast<uint32_t>(driver_number(cfg, "opcua_client", "publish_ms", 500)));
    timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, "opcua_client", "timeout_ms", 5000));
    FlowConfig fc;
    fc.poll_ms = publish_ms_;
    fc.timeout_ms = timeout_ms_;
    fc.reconnect_ms = static_cast<uint32_t>(driver_number(cfg, "opcua_client", "reconnect_ms", 1000));     // (doubled up to 30 s)
    fc.reconnect_max_ms = 30000;
    flow_config(fc);
    // (the time beyond the keep-alive window before the server counts as gone: what the network and the server's
    // timers may add: a tenth of timeout_ms, 0.1 .. 0.5 s)
    grace_ms_ = std::clamp<uint32_t>(timeout_ms_ / 10, 100, 500);
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        Tag* status = tags().find(*st);
        if(!status) HML_WARN("opcua_client: unknown status_tag '%s'", st->c_str());
        flow_status_tag(status);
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
            if(it.writable) written_.push_back(items_.size());
            items_.push_back(std::move(it));
        }
    }
    ok_ = true;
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
    // session that is alive never gets near it: the client always has a Publish request at the server and sends the next
    // as each is answered - at least every timeout_ms (the keep-alive) - and gives the session up after about timeout_ms
    // without one; 4 x timeout_ms, at least 10 s, is well above the longest quiet time of a live session. (The server
    // may revise it; open62541 grants anything up to its maximum.)
    cc->requestedSessionTimeout = static_cast<UA_UInt32>(std::min<uint64_t>(std::max<uint64_t>(10000, 4ull * timeout_ms_), 0xFFFFFFFFull));
    cc->clientContext = this;
    cc->stateCallback = on_state;
    // (noReconnect stays off: open62541 also uses its reconnect to move from the None channel it
    // finds the endpoints with to the secure one. A lost session is FlowDriver's: a new client.)
    UA_Client* c = UA_Client_newWithConfig(cc);
    if(!c) { HML_ERROR("opcua_client: cannot create the client"); UA_ClientConfig_clear(cc); }
    return c;
}

bool OpcUaClientDriver::session_active() const
{
    if(!client_) return false;
    UA_SecureChannelState ch;
    UA_SessionState ss;
    UA_Client_getState(client_, &ch, &ss, nullptr);
    return ss == UA_SESSIONSTATE_ACTIVATED;
}

// Ok: the node is found (and, written, its data type known), or it is not - that tag is greyed and the rest goes on; a
// lost connection: that.
Answer OpcUaClientDriver::resolve(Item& it)
{
    UA_NodeId_clear(&it.node);
    { std::lock_guard<std::mutex> l(mu_); it.type = nullptr; }
    UA_StatusCode rc;
    if(it.node_text.rfind("nsu=", 0) == 0) {
        UA_ExpandedNodeId en;
        rc = UA_ExpandedNodeId_parse(&en, UA_STRING(const_cast<char*>(it.node_text.c_str())));
        if(rc != UA_STATUSCODE_GOOD) { HML_WARN("opcua_client: '%s' is not a node id", it.node_text.c_str()); return Answer::refused(); }
        UA_UInt16 ns = 0;
        rc = UA_Client_NamespaceGetIndex(client_, &en.namespaceUri, &ns);
        if(rc != UA_STATUSCODE_GOOD) {
            UA_ExpandedNodeId_clear(&en);
            if(Answer a = service_answer(rc, session_active()); a.lost()) return lost(a);
            HML_WARN("opcua_client: the server has no namespace for '%s'", it.node_text.c_str());
            return Answer::refused();
        }
        UA_NodeId_copy(&en.nodeId, &it.node);
        it.node.namespaceIndex = ns;
        UA_ExpandedNodeId_clear(&en);
    }
    else {
        rc = UA_NodeId_parse(&it.node, UA_STRING(const_cast<char*>(it.node_text.c_str())));
        if(rc != UA_STATUSCODE_GOOD) { HML_WARN("opcua_client: '%s' is not a node id", it.node_text.c_str()); return Answer::refused(); }
    }
    if(it.writable) {
        UA_DataValue dv;
        UA_DataValue_init(&dv);
        rc = read_attribute(client_, it.node, UA_ATTRIBUTEID_DATATYPE, &dv);
        if(Answer a = service_answer(rc, session_active()); a.lost()) { UA_DataValue_clear(&dv); return lost(a); }
        if(rc == UA_STATUSCODE_GOOD) rc = node_status(dv);                  // (the node's answer: no type, the connection stays)
        if(rc == UA_STATUSCODE_GOOD && !UA_Variant_hasScalarType(&dv.value, &UA_TYPES[UA_TYPES_NODEID])) rc = UA_STATUSCODE_BADUNEXPECTEDERROR;
        if(UA_StatusCode_isBad(rc)) { HML_WARN("opcua_client: '%s': %s", it.node_text.c_str(), UA_StatusCode_name(rc)); UA_DataValue_clear(&dv); return Answer::refused(); }
        const UA_DataType* type = UA_findDataType(static_cast<const UA_NodeId*>(dv.value.data));
        { std::lock_guard<std::mutex> l(mu_); it.type = type; }
        UA_DataValue_clear(&dv);
        // (the heartbeat on a Boolean node: it would never change - driver.hpp heartbeat_on_bit)
        if(it.tag == heartbeat_tag() && type == &UA_TYPES[UA_TYPES_BOOLEAN]) heartbeat_on_bit();
    }
    return Answer::ok();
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
    const bool num = variant_number(v, n);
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

Answer OpcUaClientDriver::write(size_t row, const Value& v)
{
    const size_t i = written_[row];
    Item& it = items_[i];
    if(pending_.lost()) return pending_;                   // (the connection was found lost after the last write: not sent)
    Encoded e;
    // (a value the node's type does not hold: not sent - not the server's refusal; it was said as one, and the OFF of a
    // held button kept a lasting "refused by the device" sign: #452 BUG-3)
    if(std::string why = encode(node_type(it), v, &e); !why.empty()) {
        if(it.readable) { std::lock_guard<std::mutex> l(mu_); reread_.push_back(i); }      // (as misfit)
        return Answer::not_sent("'" + it.node_text + "': " + why);
    }
    UA_WriteValue wv;
    UA_WriteValue_init(&wv);
    wv.nodeId = it.node;                                   // (shallow copies: not cleared here)
    wv.attributeId = UA_ATTRIBUTEID_VALUE;
    wv.value.value = e.var;
    wv.value.hasValue = true;
    UA_WriteRequest req;
    UA_WriteRequest_init(&req);
    req.nodesToWrite = &wv;
    req.nodesToWriteSize = 1;
    UA_WriteResponse resp = UA_Client_Service_write(client_, req);
    const UA_StatusCode service = resp.responseHeader.serviceResult;
    const UA_StatusCode node = service != UA_STATUSCODE_GOOD ? service : resp.resultsSize == 1 ? resp.results[0] : UA_STATUSCODE_BADUNEXPECTEDERROR;
    UA_WriteResponse_clear(&resp);
    // no answer within timeout_ms, the channel or the session went (BadTimeout, BadSecureChannelClosed ...): the server may
    // have taken the value or not - not a refusal (review 5, Q3-4: a server that answered late had it, and the HMI said "not
    // written" and showed the value that was not sent as the server's). Only the request's status says so: the node's
    // (results[0]) is the server's answer about the node - a gateway's BadNoCommunication for a device that is away is a
    // refusal of this write (Q4-3; as 0.10.0)
    Answer a = service_answer(service, session_active());
    if(a.lost()) {
        a.why = it.tag->name() + " -> '" + it.node_text + "': " + (a.kind == Outcome::NoAnswer ? "no answer (" + a.why + ") - the server may hold it or not" : a.why);
        return lost(a);
    }
    a = node == UA_STATUSCODE_GOOD ? Answer::ok() : Answer::refused(std::string("the server answered ") + UA_StatusCode_name(node));
    if(a.kind == Outcome::Refused && !heartbeat_quiet(*it.tag))       // (a heartbeat refused again: said once)
        HML_WARN("opcua_client: %s -> '%s' not written: %s", it.tag->name().c_str(), it.node_text.c_str(), a.why.c_str());
    if(a.kind == Outcome::Ok && (!it.readable || it.tag == heartbeat_tag())) return a;      // (a beat: nothing to show again)
    // The value is read back - written or refused: the tag shows only what is read (#483), and the subscription sends
    // changes only - a write the server took without a change (it kept or limited the value) would leave a widget the
    // person moved at what was written (the read is "the read after the write": Tag::command). A read without an answer
    // loses the connection - at the next pump: the write itself was answered.
    UA_DataValue dv;
    UA_DataValue_init(&dv);
    const UA_StatusCode rc = read_attribute(client_, it.node, UA_ATTRIBUTEID_VALUE, &dv);
    // (a node that answers no good value - a gateway's BadNoCommunication - is left as the subscription shows it, as 0.10.0)
    if(rc == UA_STATUSCODE_GOOD && UA_StatusCode_isEqualTop(node_status(dv), UA_STATUSCODE_GOOD) && dv.hasValue) on_value(i, &dv);
    UA_DataValue_clear(&dv);
    if(Answer rb = service_answer(rc, session_active()); rb.lost() && !pending_.lost()) {
        rb.why = "reading '" + it.node_text + "' back: " + rb.why;
        pending_ = lost(rb);
    }
    return a;
}

// inc / dec / toggle (FlowDriver::read_modify): the node's Value read now. A bad status of the node, a value that is no
// number: Refused. (A gateway server may answer a value written a moment ago with the old one - Q5B-4: outside what
// an inc can promise, README.)
Answer OpcUaClientDriver::read_row(size_t row, double& value)
{
    Item& it = items_[written_[row]];
    if(pending_.lost()) return pending_;
    if(UA_NodeId_isNull(&it.node)) return Answer::refused("'" + it.node_text + "' was not found on the server");
    UA_DataValue dv;
    UA_DataValue_init(&dv);
    const UA_StatusCode rc = read_attribute(client_, it.node, UA_ATTRIBUTEID_VALUE, &dv);
    Answer a = service_answer(rc, session_active());
    std::string why;
    if(a.kind == Outcome::Ok) {
        if(!UA_StatusCode_isEqualTop(node_status(dv), UA_STATUSCODE_GOOD)) why = std::string("the server answered ") + UA_StatusCode_name(node_status(dv));
        else if(!dv.hasValue || !UA_Variant_isScalar(&dv.value) || !variant_number(dv.value, value)) why = "'" + it.node_text + "' holds no number";
    }
    UA_DataValue_clear(&dv);
    if(a.lost()) { a.why = "reading '" + it.node_text + "': " + a.why; return lost(a); }
    if(a.kind != Outcome::Ok) return a;
    return why.empty() ? Answer::ok() : Answer::refused(why);
}

// The channel goes down before it was ever open (CONNECTED, HEL_SENT ... back to CONNECTING / CLOSED): a server - or
// something in between - that takes the TCP connection and closes it. open62541 connects again at once by itself, and
// that went on about 230 times a second within one try (review 5, Q3-10): connect_session counts it as a failed try. (A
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

Answer OpcUaClientDriver::connect_session()
{
    ch_opened_ = false;
    early_drops_ = 0;
    ch_prev_ = UA_SECURECHANNELSTATE_CLOSED;
    UA_StatusCode rc = UA_Client_connectAsync(client_, endpoint_.c_str());
    if(rc != UA_STATUSCODE_GOOD) return Answer::broken(UA_StatusCode_name(rc));
    const uint32_t t0 = millis();
    while(running()) {
        UA_Client_run_iterate(client_, 20);
        UA_SecureChannelState ch;
        UA_SessionState ss;
        UA_StatusCode status = UA_STATUSCODE_GOOD;
        UA_Client_getState(client_, &ch, &ss, &status);
        if(ss == UA_SESSIONSTATE_ACTIVATED) return Answer::ok();
        if(status != UA_STATUSCODE_GOOD) return Answer::broken(UA_StatusCode_name(status));
        if(early_drops_ > 0) return Answer::broken(UA_StatusCode_name(UA_STATUSCODE_BADCONNECTIONCLOSED));     // (taken and closed: on_state)
        if(millis() - t0 > timeout_ms_) return lost(Answer::no_answer(UA_StatusCode_name(UA_STATUSCODE_BADTIMEOUT)));
    }
    return Answer::ok();                                   // (stopped: FlowDriver closes it)
}

// maxKeepAliveCount for a publishing interval: a keep-alive at least every timeout_ms (decided in #483)
static UA_UInt32 keepalive_count(uint32_t timeout_ms, double interval_ms)
{
    if(interval_ms < 1) interval_ms = 1;
    return static_cast<UA_UInt32>(std::max(1.0, std::ceil(static_cast<double>(timeout_ms) / interval_ms)));
}

// The subscription and its monitored items. A node the server does not take is greyed (refused); the others go on.
Answer OpcUaClientDriver::subscribe()
{
    UA_CreateSubscriptionRequest req = UA_CreateSubscriptionRequest_default();
    req.requestedPublishingInterval = publish_ms_;
    req.requestedMaxKeepAliveCount = keepalive_count(timeout_ms_, publish_ms_);
    req.requestedLifetimeCount = std::max<UA_UInt32>(req.requestedLifetimeCount, 3 * req.requestedMaxKeepAliveCount);
    UA_CreateSubscriptionResponse resp;
    UA_CreateSubscriptionResponse_init(&resp);
    __UA_Client_Service(client_, &req, &UA_TYPES[UA_TYPES_CREATESUBSCRIPTIONREQUEST], &resp, &UA_TYPES[UA_TYPES_CREATESUBSCRIPTIONRESPONSE]);
    const UA_StatusCode rc = resp.responseHeader.serviceResult;
    sub_id_ = rc == UA_STATUSCODE_GOOD ? resp.subscriptionId : 0;
    double interval = resp.revisedPublishingInterval;
    UA_UInt32 count = resp.revisedMaxKeepAliveCount;
    UA_CreateSubscriptionResponse_clear(&resp);
    if(rc != UA_STATUSCODE_GOOD) {
        Answer a = service_answer(rc, session_active());
        if(a.lost()) return lost(a);
        // (a server that does not make subscriptions for this client: nothing to read - tried again after the back-off)
        return Answer::broken("no subscription: " + a.why);
    }
    // The server chose another publishing interval (open62541 takes 100 ms at least): the keep-alive count is asked
    // again for it - the window stays about timeout_ms
    if(UA_UInt32 want = keepalive_count(timeout_ms_, interval); count > want && interval > 0) {
        UA_ModifySubscriptionRequest mod;
        UA_ModifySubscriptionRequest_init(&mod);
        mod.subscriptionId = sub_id_;
        mod.requestedPublishingInterval = interval;
        mod.requestedMaxKeepAliveCount = want;
        mod.requestedLifetimeCount = std::max<UA_UInt32>(10000, 3 * want);
        mod.priority = req.priority;
        UA_ModifySubscriptionResponse mresp;
        UA_ModifySubscriptionResponse_init(&mresp);
        __UA_Client_Service(client_, &mod, &UA_TYPES[UA_TYPES_MODIFYSUBSCRIPTIONREQUEST], &mresp, &UA_TYPES[UA_TYPES_MODIFYSUBSCRIPTIONRESPONSE]);
        const UA_StatusCode mrc = mresp.responseHeader.serviceResult;
        if(mrc == UA_STATUSCODE_GOOD) { interval = mresp.revisedPublishingInterval; count = mresp.revisedMaxKeepAliveCount; }
        UA_ModifySubscriptionResponse_clear(&mresp);
        if(Answer a = service_answer(mrc, session_active()); a.lost()) return lost(a);
    }
    // (a server looks at its keep-alive count once per publishing interval: a keep-alive may come up to one interval after
    // interval x count - a correct server is never dropped for that)
    window_ms_ = static_cast<uint32_t>(std::min(3600000.0, std::ceil(std::max(1.0, interval) * (std::max<UA_UInt32>(1, count) + 1.0))));

    // the monitored items: clientHandle = the row
    std::vector<size_t> rows;
    for(size_t i = 0; i < items_.size(); i++) {
        if(UA_NodeId_isNull(&items_[i].node)) { items_[i].tag->set_device_refused(true); continue; }
        rows.push_back(i);
    }
    for(size_t from = 0; from < rows.size(); from += kItemsPerCall) {
        const size_t n = std::min(kItemsPerCall, rows.size() - from);
        std::vector<UA_MonitoredItemCreateRequest> mr(n);
        for(size_t k = 0; k < n; k++) {
            const size_t i = rows[from + k];
            mr[k] = UA_MonitoredItemCreateRequest_default(items_[i].node);       // (the node id: a shallow copy, not cleared here)
            mr[k].requestedParameters.samplingInterval = publish_ms_;
            mr[k].requestedParameters.clientHandle = static_cast<UA_UInt32>(i);
        }
        UA_CreateMonitoredItemsRequest mreq;
        UA_CreateMonitoredItemsRequest_init(&mreq);
        mreq.subscriptionId = sub_id_;
        mreq.timestampsToReturn = UA_TIMESTAMPSTORETURN_SOURCE;
        mreq.itemsToCreate = mr.data();
        mreq.itemsToCreateSize = n;
        UA_CreateMonitoredItemsResponse mresp;
        UA_CreateMonitoredItemsResponse_init(&mresp);
        __UA_Client_Service(client_, &mreq, &UA_TYPES[UA_TYPES_CREATEMONITOREDITEMSREQUEST], &mresp, &UA_TYPES[UA_TYPES_CREATEMONITOREDITEMSRESPONSE]);
        const UA_StatusCode service = mresp.responseHeader.serviceResult;
        Answer a = service_answer(service, session_active());
        for(size_t k = 0; k < n && !a.lost(); k++) {
            Item& it = items_[rows[from + k]];
            const UA_StatusCode rc_node = service != UA_STATUSCODE_GOOD ? service : mresp.resultsSize == n ? mresp.results[k].statusCode : UA_STATUSCODE_BADUNEXPECTEDERROR;
            if(rc_node == UA_STATUSCODE_GOOD) { it.monitored = true; continue; }
            HML_WARN("opcua_client: '%s': %s", it.node_text.c_str(), UA_StatusCode_name(rc_node));
            it.tag->set_device_refused(true);
        }
        UA_CreateMonitoredItemsResponse_clear(&mresp);
        if(a.lost()) return lost(a);
    }
    return Answer::ok();
}

Answer OpcUaClientDriver::open()
{
    closing_ = quiet_ = read_missing_ = false;
    pending_ = Answer::ok();
    sub_id_ = 0;
    window_ms_ = 0;
    publish_out_ = 0;
    publish_max_ = kPublishRequests;
    acks_.clear();
    for(Item& it : items_) it.monitored = it.first = false;
    { std::lock_guard<std::mutex> l(mu_); reread_.clear(); }
    client_ = make_client();
    if(!client_) return Answer::broken("the client cannot be made (see above)");
    if(Answer a = connect_session(); a.kind != Outcome::Ok || !running()) return a;
    for(Item& it : items_) {
        const Answer a = resolve(it);
        if(a.lost()) return a;
        if(a.kind != Outcome::Ok) it.tag->set_device_refused(true);         // (no such node: no value)
        if(!running()) return Answer::ok();
    }
    if(Answer a = subscribe(); a.kind != Outcome::Ok) return a;
    last_heard_ = millis();
    publish();
    return pending_;
}

void OpcUaClientDriver::close()
{
    if(!client_) return;
    // a server that does not answer is not asked to close the session (that waited timeout_ms once more): the channel is
    // closed, the server drops the session when it times out
    const bool quiet = quiet_ || (keepalive_deadline_ms() != 0 && static_cast<int32_t>(millis() - keepalive_deadline_ms()) >= 0);
    closing_ = true;
    t_closing = !running();                                // (not when the connection was lost: that is news)
    if(quiet) UA_Client_disconnectSecureChannel(client_);
    UA_Client_disconnect(client_);
    UA_Client_delete(client_);
    t_closing = false;
    client_ = nullptr;
    sub_id_ = 0;
}

// The Publish requests the server holds for this client: it answers one with the data changes of a publishing interval,
// or with a keep-alive when there were none for maxKeepAliveCount intervals. (open62541's own subscription code is not
// used: it has no word for a keep-alive, and its own watch waits publishing interval x maxKeepAliveCount + timeout_ms.)
void OpcUaClientDriver::publish()
{
    while(sub_id_ != 0 && publish_out_ < publish_max_ && !pending_.lost()) {
        UA_PublishRequest req;
        UA_PublishRequest_init(&req);
        req.requestHeader.timeoutHint = 10 * 60 * 1000;    // (the server holds it until it has something: the keep-alive comes before)
        req.subscriptionAcknowledgements = acks_.empty() ? nullptr : acks_.data();
        req.subscriptionAcknowledgementsSize = acks_.size();
        UA_UInt32 id = 0;
        const UA_StatusCode rc = __UA_Client_AsyncService(client_, &req, &UA_TYPES[UA_TYPES_PUBLISHREQUEST], publish_answer,
                                                          &UA_TYPES[UA_TYPES_PUBLISHRESPONSE], this, &id);
        if(rc != UA_STATUSCODE_GOOD) {
            const Answer a = service_answer(rc, session_active());
            pending_ = lost(a.lost() ? a : Answer::broken(std::string("publish: ") + UA_StatusCode_name(rc)));
            return;
        }
        acks_.clear();
        publish_out_++;
    }
}

void OpcUaClientDriver::publish_answer(UA_Client*, void* self, UA_UInt32, void* response)
{
    static_cast<OpcUaClientDriver*>(self)->on_publish(*static_cast<const UA_PublishResponse*>(response));
}

void OpcUaClientDriver::on_publish(const UA_PublishResponse& r)
{
    if(publish_out_ > 0) publish_out_--;
    if(closing_ || sub_id_ == 0) return;
    const UA_StatusCode rc = r.responseHeader.serviceResult;
    if(rc == UA_STATUSCODE_BADTOOMANYPUBLISHREQUESTS) { publish_max_ = 1; return; }      // (a server that holds one at a time)
    if(rc != UA_STATUSCODE_GOOD) {
        const Answer a = service_answer(rc, session_active());
        if(a.lost() && !pending_.lost()) pending_ = lost(Answer{ a.kind, "the subscription: " + a.why, -1 });
        return;                                            // (another refusal: asked again - the keep-alive timer watches)
    }
    if(r.subscriptionId != sub_id_) return;
    last_heard_ = millis();
    const UA_NotificationMessage& m = r.notificationMessage;
    if(m.notificationDataSize > 0) {
        for(size_t k = 0; k < r.availableSequenceNumbersSize; k++)
            if(r.availableSequenceNumbers[k] == m.sequenceNumber) { acks_.push_back({ sub_id_, m.sequenceNumber }); break; }
    }
    else if(!all_first_values()) read_missing_ = true;     // (a keep-alive: the server has nothing more to send)
    for(size_t n = 0; n < m.notificationDataSize; n++) {
        const UA_ExtensionObject& x = m.notificationData[n];
        if(x.encoding != UA_EXTENSIONOBJECT_DECODED && x.encoding != UA_EXTENSIONOBJECT_DECODED_NODELETE) continue;
        if(x.content.decoded.type == &UA_TYPES[UA_TYPES_DATACHANGENOTIFICATION]) {
            const auto* dc = static_cast<const UA_DataChangeNotification*>(x.content.decoded.data);
            for(size_t k = 0; k < dc->monitoredItemsSize; k++) {
                const UA_MonitoredItemNotification& mi = dc->monitoredItems[k];
                if(mi.clientHandle >= items_.size()) continue;
                items_[mi.clientHandle].first = true;
                on_value(mi.clientHandle, &mi.value);
            }
        }
        else if(x.content.decoded.type == &UA_TYPES[UA_TYPES_STATUSCHANGENOTIFICATION]) {
            // the subscription's state changed on the server: a bad one is a subscription that is gone (BadTimeout: its
            // lifetime ran out) - made again with the session
            const auto* sc = static_cast<const UA_StatusChangeNotification*>(x.content.decoded.data);
            if(UA_StatusCode_isBad(sc->status) && !pending_.lost())
                pending_ = lost(Answer::broken(std::string("the subscription: ") + UA_StatusCode_name(sc->status)));
        }
    }
}

// The values of the monitored items whose first notification did not come before a keep-alive (a server that should
// have sent it): read once, as they would have come.
Answer OpcUaClientDriver::read_missing()
{
    read_missing_ = false;
    std::vector<size_t> which;
    for(size_t i = 0; i < items_.size(); i++) if(items_[i].monitored && !items_[i].first) which.push_back(i);
    if(!which.empty() && !missing_said_) {
        missing_said_ = true;
        HML_INFO("opcua_client %s: the server sent a keep-alive before the first value of %zu node(s) (e.g. '%s'): read instead",
                 endpoint_.c_str(), which.size(), items_[which[0]].node_text.c_str());
    }
    return read_values(which, "reading the values that did not come", true);
}

// The Value of these items in one Read: each goes to its tag as a value of the subscription does (on_value: a bad status
// greys the tag). first: the first value of a monitored item (one that did not come before is not known: greyed).
Answer OpcUaClientDriver::read_values(const std::vector<size_t>& which, const char* what, bool first)
{
    if(which.empty()) return Answer::ok();
    std::vector<UA_ReadValueId> ids;
    for(size_t i : which) {
        UA_ReadValueId id;
        UA_ReadValueId_init(&id);
        id.nodeId = items_[i].node;                        // (a shallow copy: not cleared here)
        id.attributeId = UA_ATTRIBUTEID_VALUE;
        ids.push_back(id);
    }
    UA_ReadRequest req;
    UA_ReadRequest_init(&req);
    req.nodesToRead = ids.data();
    req.nodesToReadSize = ids.size();
    req.timestampsToReturn = UA_TIMESTAMPSTORETURN_SOURCE;
    UA_ReadResponse resp = UA_Client_Service_read(client_, req);
    const UA_StatusCode rc = resp.responseHeader.serviceResult;
    Answer a = service_answer(rc, session_active());
    if(a.kind == Outcome::Ok && resp.resultsSize == ids.size()) {
        for(size_t k = 0; k < which.size(); k++) {
            Item& it = items_[which[k]];
            if(first && it.first) continue;                // (it came meanwhile)
            it.first = it.first || first;
            on_value(which[k], &resp.results[k]);
        }
    }
    else if(!a.lost()) {
        HML_WARN("opcua_client %s: %s: %s", endpoint_.c_str(), what, UA_StatusCode_name(rc != UA_STATUSCODE_GOOD ? rc : UA_STATUSCODE_BADUNEXPECTEDERROR));
        if(first) for(size_t i : which) { items_[i].first = true; items_[i].tag->set_device_refused(true); }      // (not known: greyed)
    }
    UA_ReadResponse_clear(&resp);
    if(a.lost()) { a.why = std::string(what) + ": " + a.why; return lost(a); }
    return Answer::ok();
}

bool OpcUaClientDriver::all_first_values() const
{
    for(const Item& it : items_) if(it.monitored && !it.first) return false;
    return true;
}

Answer OpcUaClientDriver::pump(uint32_t wait_ms)
{
    if(pending_.lost()) return pending_;
    const UA_StatusCode rc = UA_Client_run_iterate(client_, wait_ms);
    if(pending_.lost()) return pending_;
    UA_SecureChannelState ch;
    UA_SessionState ss;
    UA_StatusCode status = UA_STATUSCODE_GOOD;
    UA_Client_getState(client_, &ch, &ss, &status);
    if(rc != UA_STATUSCODE_GOOD || ss != UA_SESSIONSTATE_ACTIVATED) {
        const UA_StatusCode why = rc != UA_STATUSCODE_GOOD ? rc : status != UA_STATUSCODE_GOOD ? status : UA_STATUSCODE_BADSESSIONCLOSED;
        return lost(service_answer(why, false));
    }
    if(read_missing_) if(Answer a = read_missing(); a.lost()) return a;
    std::vector<size_t> again;
    { std::lock_guard<std::mutex> l(mu_); again.swap(reread_); }
    std::sort(again.begin(), again.end());
    again.erase(std::unique(again.begin(), again.end()), again.end());
    again.erase(std::remove_if(again.begin(), again.end(), [this](size_t i) { return UA_NodeId_isNull(&items_[i].node); }), again.end());
    if(Answer a = read_values(again, "reading a value that was not sent", false); a.lost()) return a;
    publish();
    return pending_;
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
