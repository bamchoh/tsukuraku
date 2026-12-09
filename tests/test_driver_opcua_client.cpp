// OPC UA client driver: against an open62541 server in the same process, without security and
// with Sign & Encrypt (test certificates in tests/assets/opcua). Grouped by ISO/IEC 25010
// characteristic.
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "write_tag.hpp"
#include "reconnect_read_first.hpp"
#include "refused_release.hpp"
#include "project.hpp"
#include "tag.hpp"
#include "util.hpp"
#include "write_watch.hpp"
#include "link_proxy.hpp"
#include "temp_dir.hpp"

#if defined(HML_WITH_OPCUA)

#if defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include <open62541/plugin/accesscontrol_default.h>
#include <open62541/plugin/log_stdout.h>
#include <open62541/plugin/pki_default.h>
#include <open62541/server.h>
#include <open62541/server_config_default.h>
#if defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif

#include <atomic>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef HML_TEST_SOURCE_DIR
#  error "HML_TEST_SOURCE_DIR must point at the repository root"
#endif

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

// The same file as the project names it: a certificate is a file inside the project folder (review 4 SEC1), which is the
// folder of the test certificates here.
std::string asset(const char* name);
std::string rel_asset(const char* name)
{
    const std::string full = asset(name);
    project().set_dir(full.substr(0, full.find_last_of('/')));
    return name;
}

std::string asset(const char* name)
{
    const char* env = std::getenv("HML_TEST_SOURCE_DIR");
    return std::string(env && *env ? env : HML_TEST_SOURCE_DIR) + "/tests/assets/opcua/" + name;
}

UA_ByteString load(const std::string& path)
{
    auto d = read_file(path, 1 << 20);
    REQUIRE(d);
    UA_ByteString b;
    UA_ByteString_allocBuffer(&b, d->size());
    std::memcpy(b.data, d->data(), d->size());
    return b;
}

// ---------------------------------------------------------------- log capture
std::mutex g_mu;
std::vector<std::string> g_log;
void capture(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_mu); g_log.push_back(m); }
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(g_mu); g_log.clear(); } set_log_sink(capture); }
    ~LogCapture() { set_log_sink(nullptr); }
    bool has(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_mu);
        for(const auto& m : g_log) if(m.find(part) != std::string::npos) return true;
        return false;
    }
};

// ---------------------------------------------------------------- the server
uint16_t s_port = static_cast<uint16_t>(25600 + (millis() % 300));     // (below the ports Linux gives to clients, 32768 ..)

struct ServerOptions {
    const char* cert = "server";       // nullptr: no security at all (None only)
    bool secure_only = true;           // None only for discovery: no session without security
    bool users = false;                // user "op" / "pw-123" only, no anonymous
    bool trust_any_client = false;     // false: only client.der (a real server trusts the clients it knows)
};

class TestServer {
public:
    explicit TestServer(ServerOptions o = {}) : opt_(o)
    {
        for(int attempt = 0; attempt < 10 && !server_; attempt++) {
            port = s_port++;
            if(!start()) { if(server_) { UA_Server_delete(server_); server_ = nullptr; } }
        }
        REQUIRE(server_);
        running_ = true;
        thread_ = std::thread([this] {
            while(running_) {
                if(paused_) { idle_ = true; sleep_ms(5); continue; }
                idle_ = false;
                UA_Server_run_iterate(server_, true);
            }
        });
    }
    ~TestServer() { shutdown(); }
    void shutdown()
    {
        if(!server_) return;
        running_ = false;
        thread_.join();
        UA_Server_run_shutdown(server_);
        UA_Server_delete(server_);
        server_ = nullptr;
    }
    std::string url() const { return "opc.tcp://localhost:" + std::to_string(port); }
    std::string node(const char* name) const { return "ns=" + std::to_string(ns) + ";s=" + name; }
    UA_NodeId id(const char* name) const { return UA_NODEID_STRING(ns, const_cast<char*>(name)); }
    double number(const char* name)
    {
        UA_Variant v;
        UA_Variant_init(&v);
        double r = -9999;
        if(UA_Server_readValue(server_, id(name), &v) == UA_STATUSCODE_GOOD && UA_Variant_isScalar(&v)) {
            if(v.type == &UA_TYPES[UA_TYPES_DOUBLE]) r = *static_cast<UA_Double*>(v.data);
            else if(v.type == &UA_TYPES[UA_TYPES_INT16]) r = *static_cast<UA_Int16*>(v.data);
            else if(v.type == &UA_TYPES[UA_TYPES_INT32]) r = *static_cast<UA_Int32*>(v.data);
            else if(v.type == &UA_TYPES[UA_TYPES_BOOLEAN]) r = *static_cast<UA_Boolean*>(v.data);
        }
        UA_Variant_clear(&v);
        return r;
    }
    std::string text(const char* name)
    {
        UA_Variant v;
        UA_Variant_init(&v);
        std::string r;
        if(UA_Server_readValue(server_, id(name), &v) == UA_STATUSCODE_GOOD && v.type == &UA_TYPES[UA_TYPES_STRING]) {
            auto* s = static_cast<UA_String*>(v.data);
            r.assign(reinterpret_cast<char*>(s->data), s->length);
        }
        UA_Variant_clear(&v);
        return r;
    }
    template <class T> void set(const char* name, T value, int type)
    {
        UA_Variant v;
        UA_Variant_setScalar(&v, &value, &UA_TYPES[type]);
        REQUIRE(UA_Server_writeValue(server_, id(name), v) == UA_STATUSCODE_GOOD);
    }

    // the node takes writes, or refuses them (BadNotWritable)
    void writable(const char* name, bool on)
    {
        REQUIRE(UA_Server_writeAccessLevel(server_, id(name), static_cast<UA_Byte>(UA_ACCESSLEVELMASK_READ | (on ? UA_ACCESSLEVELMASK_WRITE : 0))) == UA_STATUSCODE_GOOD);
    }

    // the nodes the clients write, in the order the writes come (written())
    void record_writes(const char* name)
    {
        UA_ValueCallback cb{};
        cb.onWrite = [](UA_Server*, const UA_NodeId*, void*, const UA_NodeId* node, void* ctx, const UA_NumericRange*, const UA_DataValue*) {
            auto* self = static_cast<TestServer*>(ctx);
            std::lock_guard<std::mutex> l(self->written_mu_);
            self->written_.emplace_back(reinterpret_cast<const char*>(node->identifier.string.data), node->identifier.string.length);
        };
        REQUIRE(UA_Server_setNodeContext(server_, id(name), this) == UA_STATUSCODE_GOOD);
        REQUIRE(UA_Server_setVariableNode_valueCallback(server_, id(name), cb) == UA_STATUSCODE_GOOD);
    }
    std::vector<std::string> written() { std::lock_guard<std::mutex> l(written_mu_); return written_; }
    // true: the server stops answering - it hangs; the TCP connections stay open, what comes waits in them. false: it
    // goes on (and does what waited).
    // (it waits until the server's thread is out of the iterate it was in: what came meanwhile was still done)
    void pause(bool on)
    {
        paused_ = on;
        for(int i = 0; on && !idle_ && i < 400; i++) sleep_ms(5);
        REQUIRE((!on || idle_));
    }
    void written_clear() { std::lock_guard<std::mutex> l(written_mu_); written_.clear(); }
    // The node "Gate" as a gateway server has it (Tsukuraku's opcua_server, a Modbus or S7 gateway): its value is a
    // device's behind the server. Away: the server answers BadNoCommunication for that node - reads and writes - and
    // goes on answering everything else.
    void gate_away(bool on) { gate_away_ = on; }
    int gate_value() const { return gate_value_; }
    // the sessions the server holds now (also those of clients that are gone and did not close theirs)
    size_t sessions() { return UA_Server_getStatistics(server_).ss.currentSessionCount; }

    uint16_t port = 0;
    UA_UInt16 ns = 0;

private:
    std::mutex written_mu_;
    std::vector<std::string> written_;
    bool start()
    {
        UA_ServerConfig cfg;
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.logging = UA_Log_Stdout_new(std::getenv("HML_TEST_UA_SERVER_LOG") ? UA_LOGLEVEL_INFO : UA_LOGLEVEL_FATAL);
        UA_StatusCode rc;
        if(!opt_.cert) rc = UA_ServerConfig_setMinimal(&cfg, port, nullptr);
        else {
            UA_ByteString cert = load(asset((std::string(opt_.cert) + ".der").c_str()));
            UA_ByteString key = load(asset((std::string(opt_.cert) + ".key").c_str()));
            UA_ByteString client = load(asset("client.der"));
            rc = UA_ServerConfig_setDefaultWithSecurityPolicies(&cfg, port, &cert, &key, opt_.trust_any_client ? nullptr : &client,
                                                                opt_.trust_any_client ? 0 : 1, nullptr, 0, nullptr, 0);
            UA_ByteString_clear(&client);
            if(opt_.trust_any_client) {
                cfg.secureChannelPKI.clear(&cfg.secureChannelPKI);
                UA_CertificateVerification_AcceptAll(&cfg.secureChannelPKI);
                cfg.sessionPKI.clear(&cfg.sessionPKI);
                UA_CertificateVerification_AcceptAll(&cfg.sessionPKI);
            }
            // secure only: None is there for finding the endpoints (GetEndpoints), as on real servers
            cfg.securityPolicyNoneDiscoveryOnly = opt_.secure_only;
            UA_ByteString_clear(&cert);
            UA_ByteString_clear(&key);
            UA_String_clear(&cfg.applicationDescription.applicationUri);
            cfg.applicationDescription.applicationUri = UA_STRING_ALLOC("urn:hml:test:server");
            for(size_t i = 0; i < cfg.endpointsSize; i++) {
                UA_String_clear(&cfg.endpoints[i].server.applicationUri);
                cfg.endpoints[i].server.applicationUri = UA_STRING_ALLOC("urn:hml:test:server");
            }
        }
        if(rc != UA_STATUSCODE_GOOD) { UA_ServerConfig_clean(&cfg); return false; }
        if(opt_.users) {
            UA_UsernamePasswordLogin login{ UA_STRING_STATIC("op"), UA_STRING_STATIC("pw-123") };
            cfg.accessControl.clear(&cfg.accessControl);
            UA_AccessControl_default(&cfg, false, nullptr, 1, &login);
        }
        server_ = UA_Server_newWithConfig(&cfg);
        if(!server_) return false;
        ns = UA_Server_addNamespace(server_, "urn:hml:test");
        add("Temp", 21.5, UA_TYPES_DOUBLE);
        add("Count", static_cast<UA_Int16>(5), UA_TYPES_INT16);
        add("Run", static_cast<UA_Boolean>(false), UA_TYPES_BOOLEAN);
        add("Big", static_cast<UA_Int32>(1), UA_TYPES_INT32);
        UA_String name = UA_STRING_STATIC("a");
        add("Name", name, UA_TYPES_STRING);
        add_gate();
        return UA_Server_run_startup(server_) == UA_STATUSCODE_GOOD;
    }
    void add_gate()
    {
        UA_VariableAttributes a = UA_VariableAttributes_default;
        a.dataType = UA_TYPES[UA_TYPES_INT16].typeId;
        a.valueRank = UA_VALUERANK_SCALAR;
        a.accessLevel = UA_ACCESSLEVELMASK_READ | UA_ACCESSLEVELMASK_WRITE;
        a.displayName = UA_LOCALIZEDTEXT(const_cast<char*>("en-US"), const_cast<char*>("Gate"));
        UA_DataSource ds{};
        ds.read = [](UA_Server*, const UA_NodeId*, void*, const UA_NodeId*, void* ctx, UA_Boolean, const UA_NumericRange*, UA_DataValue* dv) -> UA_StatusCode {
            auto* self = static_cast<TestServer*>(ctx);
            if(self->gate_away_) return UA_STATUSCODE_BADNOCOMMUNICATION;
            UA_Int16 v = static_cast<UA_Int16>(self->gate_value_.load());
            UA_Variant_setScalarCopy(&dv->value, &v, &UA_TYPES[UA_TYPES_INT16]);
            dv->hasValue = true;
            return UA_STATUSCODE_GOOD;
        };
        ds.write = [](UA_Server*, const UA_NodeId*, void*, const UA_NodeId*, void* ctx, const UA_NumericRange*, const UA_DataValue* dv) -> UA_StatusCode {
            auto* self = static_cast<TestServer*>(ctx);
            if(self->gate_away_) return UA_STATUSCODE_BADNOCOMMUNICATION;
            if(!dv->hasValue || !UA_Variant_hasScalarType(&dv->value, &UA_TYPES[UA_TYPES_INT16])) return UA_STATUSCODE_BADTYPEMISMATCH;
            self->gate_value_ = *static_cast<UA_Int16*>(dv->value.data);
            return UA_STATUSCODE_GOOD;
        };
        UA_Server_addDataSourceVariableNode(server_, id("Gate"), UA_NODEID_NUMERIC(0, UA_NS0ID_OBJECTSFOLDER), UA_NODEID_NUMERIC(0, UA_NS0ID_ORGANIZES),
                                            UA_QUALIFIEDNAME(ns, const_cast<char*>("Gate")), UA_NODEID_NUMERIC(0, UA_NS0ID_BASEDATAVARIABLETYPE), a, ds, this, nullptr);
    }
    template <class T> void add(const char* name, T value, int type)
    {
        UA_VariableAttributes a = UA_VariableAttributes_default;
        UA_Variant_setScalar(&a.value, &value, &UA_TYPES[type]);
        a.dataType = UA_TYPES[type].typeId;
        a.accessLevel = UA_ACCESSLEVELMASK_READ | UA_ACCESSLEVELMASK_WRITE;
        a.displayName = UA_LOCALIZEDTEXT(const_cast<char*>("en-US"), const_cast<char*>(name));
        UA_Server_addVariableNode(server_, id(name), UA_NODEID_NUMERIC(0, UA_NS0ID_OBJECTSFOLDER), UA_NODEID_NUMERIC(0, UA_NS0ID_ORGANIZES),
                                  UA_QUALIFIEDNAME(ns, const_cast<char*>(name)), UA_NODEID_NUMERIC(0, UA_NS0ID_BASEDATAVARIABLETYPE), a, nullptr, nullptr);
    }

    ServerOptions opt_;
    UA_Server* server_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{ false }, paused_{ false }, idle_{ false }, gate_away_{ false };
    std::atomic<int> gate_value_{ 3 };
};

int start(Runtime& rt, const json& cfg) { json arr = json::array({ cfg }); return rt.drivers.load(&arr); }

bool wait_for(Runtime& rt, const std::function<bool()>& cond, uint32_t ms = 8000)
{
    const uint32_t t0 = millis();
    while(millis() - t0 < ms) {
        rt.pump();
        if(cond()) return true;
        sleep_ms(10);
    }
    rt.pump();
    return cond();
}

json base_cfg(const TestServer& s)
{
    json map = json::array({
        json{ { "tag", "temp" }, { "node", s.node("Temp") } },
        json{ { "tag", "count" }, { "node", s.node("Count") }, { "access", "rw" } },
        json{ { "tag", "run" }, { "node", "nsu=urn:hml:test;s=Run" }, { "access", "rw" } },
        json{ { "tag", "name" }, { "node", s.node("Name") }, { "access", "rw" } },
        json{ { "tag", "big" }, { "node", s.node("Big") } },              // read only (the default)
    });
    return json{ { "type", "opcua_client" }, { "endpoint", s.url() }, { "status_tag", "online" }, { "publish_ms", 50 },
                 { "reconnect_ms", 100 }, { "timeout_ms", 3000 }, { "map", map } };
}

json secure_cfg(const TestServer& s, const char* trusted = "server.der")
{
    json c = base_cfg(s);
    c["server_cert"] = rel_asset(trusted);
    c["cert_file"] = rel_asset("client.der");
    c["key_file"] = rel_asset("client.key");
    c["application_uri"] = "urn:hml:test:client";
    if(const char* pol = std::getenv("HML_TEST_UA_POLICY")) c["policy"] = pol;
    return c;
}

struct Tags {
    Tag *temp, *count, *run, *name, *big, *online;
    explicit Tags(Runtime& rt)
    {
        temp = rt.tag("temp", TagType::Float, 0);
        count = rt.tag("count", TagType::Int, 0);
        run = rt.tag("run", TagType::Bool, 0);
        name = rt.tag("name", "");
        big = rt.tag("big", TagType::Int, 0);
        online = rt.tag("online", TagType::Bool, 0);
    }
};

} // namespace

// ================================================================ functional suitability

TEST_CASE("opcua_client: nodes are read into tags, rw rows are written back, ro rows are not")
{
    LogCapture log;
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    Tag* ghost = rt.tag("ghost", TagType::Int, 7);
    cfg["map"].push_back(json{ { "tag", "ghost" }, { "node", server.node("No_Such_Node") } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1 && t.temp->get_number() == 21.5 && t.name->get().str == "a"; }));
    CHECK(t.count->get_number() == 5);
    CHECK(log.has("no security"));
    // a node the server does not have: the tag says that it does not hold the server's value - greyed, its alarm "not
    // checked" (it kept its value, shown as good - review 4, SAF11); the others do not
    CHECK(wait_for(rt, [&] { return ghost->device_refused(); }));
    CHECK(ghost->get_number() == 7);
    CHECK_FALSE(t.temp->device_refused());
    CHECK_FALSE(t.count->device_refused());

    // changes on the server arrive (subscription)
    server.set("Temp", 30.25, UA_TYPES_DOUBLE);
    CHECK(wait_for(rt, [&] { return t.temp->get_number() == 30.25; }));
    // writes: converted to the node's type
    REQUIRE(rt.wait_writable());
    t.count->set_number(-12, nullptr);
    t.run->set_number(1, nullptr);
    t.name->set_string("auto", nullptr);
    CHECK(wait_for(rt, [&] { return server.number("Count") == -12 && server.number("Run") == 1 && server.text("Name") == "auto"; }));
    // a read-only row is never written
    t.big->set_number(77, nullptr);
    rt.pump();
    sleep_ms(300);
    CHECK(server.number("Big") == 1);
}

TEST_CASE("opcua_client: writes go out in the order they were made, not in the order of the tags (#452 P8)" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    server.record_writes("Count");
    server.record_writes("Run");
    Runtime rt;
    Tags t(rt);                                                // count is listed before run
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1; }));
    REQUIRE(rt.wait_writable());
    t.run->set_number(1, nullptr);
    t.count->set_number(-3, nullptr);
    REQUIRE(wait_for(rt, [&] { return server.written().size() >= 2; }));
    CHECK(server.written() == std::vector<std::string>{ "Run", "Count" });
    // written again before the driver is told: the newest value, at the place of the newest write
    server.written_clear();
    t.count->set_number(4, nullptr);
    t.run->set_number(0, nullptr);
    t.count->set_number(5, nullptr);
    REQUIRE(wait_for(rt, [&] { return server.written().size() >= 2; }));
    wait_for(rt, [] { return false; }, 200);
    CHECK(server.written() == std::vector<std::string>{ "Run", "Count" });
    CHECK(server.number("Count") == 5);
    CHECK(server.number("Run") == 0);
}

// ================================================================ security

TEST_CASE("opcua_client: Sign & Encrypt with a trusted server certificate")
{
    LogCapture log;
    TestServer server;                                  // secure only: no None endpoint
    Runtime rt;
    Tags t(rt);
    REQUIRE(start(rt, secure_cfg(server)) == 1);
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1 && t.temp->get_number() == 21.5; }));
    REQUIRE(rt.wait_writable());
    t.count->set_number(9, nullptr);
    CHECK(wait_for(rt, [&] { return server.number("Count") == 9; }));
    CHECK_FALSE(log.has("no security"));
}

TEST_CASE("opcua_client: a server with another certificate is refused")
{
    LogCapture log;
    TestServer server({ "other_server", true, false });  // the same application URI, another key
    Runtime rt;
    Tags t(rt);
    REQUIRE(start(rt, secure_cfg(server)) == 1);
    CHECK(wait_for(rt, [&] { return log.has("cannot connect"); }));
    sleep_ms(300);
    rt.pump();
    CHECK(t.online->get_number() == 0);
    CHECK(t.temp->get_number() == 0);                    // nothing was read from it
}

TEST_CASE("opcua_client: verify false accepts it, with a warning; no trusted certificate is refused")
{
    LogCapture log;
    TestServer server({ "other_server", true, false });
    {
        Runtime rt;
        Tags t(rt);
        json c = secure_cfg(server);
        c["verify"] = false;
        REQUIRE(start(rt, c) == 1);
        CHECK(wait_for(rt, [&] { return t.online->get_number() == 1; }));
        CHECK(log.has("certificate is not checked"));
    }
    Runtime rt;
    Tags t(rt);
    json c = secure_cfg(server);
    c.erase("server_cert");
    CHECK(start(rt, c) == 0);                            // verify without anything to trust: not started
    CHECK(log.has("no server certificate to trust"));
}

TEST_CASE("opcua_client: no security against a secure-only server does not connect")
{
    LogCapture log;
    TestServer server;
    Runtime rt;
    Tags t(rt);
    json c = base_cfg(server);
    c["security"] = "none";
    REQUIRE(start(rt, c) == 1);
    CHECK(wait_for(rt, [&] { return log.has("cannot connect"); }));
    CHECK(t.online->get_number() == 0);
}

TEST_CASE("opcua_client: user name and password; a wrong password is refused and never logged")
{
    LogCapture log;
    TestServer server({ "server", true, true });
    {
        Runtime rt;
        Tags t(rt);
        json c = secure_cfg(server);
        c["username"] = "op";
        c["password"] = "pw-123";
        REQUIRE(start(rt, c) == 1);
        CHECK(wait_for(rt, [&] { return t.online->get_number() == 1 && t.temp->get_number() == 21.5; }));
    }
    Runtime rt;
    Tags t(rt);
    json c = secure_cfg(server);
    c["username"] = "op";
    c["password"] = "wrong-secret";
    REQUIRE(start(rt, c) == 1);
    CHECK(wait_for(rt, [&] { return log.has("cannot connect"); }));
    CHECK(t.online->get_number() == 0);
    CHECK_FALSE(log.has("wrong-secret"));
    CHECK_FALSE(log.has("pw-123"));
}

TEST_CASE("opcua_client: values that do not fit the node's type are not written")
{
    LogCapture log;
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    rt.tag("temp_text", "x");
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    cfg["map"].push_back(json{ { "tag", "temp_text" }, { "node", server.node("Temp") }, { "access", "rw" } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1; }));
    REQUIRE(rt.wait_writable());
    t.count->set_number(40000, nullptr);                // Int16
    CHECK(wait_for(rt, [&] { return log.has("40000 does not fit Int16"); }));
    CHECK(server.number("Count") == 5);
    tags().find("temp_text")->set_string("hot", nullptr);
    CHECK(wait_for(rt, [&] { return log.has("text for a Double"); }));
    CHECK(server.number("Temp") == 21.5);

    // #452 BUG-3: not the server's refusal - nothing was sent; it was said as one, and the OFF of a held button kept a
    // lasting "refused by the device" sign. Asked before the tag changes (write_route: the node's type is known once
    // connected), by the same encode the send uses ...
    Driver* d = rt.drivers.all().at(0);
    std::string why;
    CHECK(d->write_route(*t.count, Value::number(40000), &why) == WriteProblem::DoesNotFit);
    CHECK(why == "40000 does not fit Int16");
    CHECK(d->write_route(*t.count, Value::number(2.5), &why) == WriteProblem::DoesNotFit);
    CHECK_FALSE(d->write_route(*t.count, Value::number(-32768)));
    CHECK(d->write_route(*tags().find("temp_text"), Value::string("hot"), &why) == WriteProblem::DoesNotFit);
    CHECK(why == "text for a Double");
    // ... and a writer that does not ask first (the heartbeat; here the OFF of a held button): "does not fit" - lasting, as
    // every OFF of a held button that was not sent (#452 Q2-5)
    write_notices_clear();
    { HeldRelease release; t.count->set_number(-40000, nullptr); }
    auto shown = [&](WriteProblem p) { for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "count" && n.why == p) return true; return false; };
    CHECK(wait_for(rt, [&] { return shown(WriteProblem::DoesNotFit); }));
    CHECK_FALSE(shown(WriteProblem::Refused));
    for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "count") CHECK(n.lasting);
    CHECK(log.has("opcua_client: writing 'count': '" + server.node("Count") + "': -40000 does not fit Int16 - not written"));
    CHECK(server.number("Count") == 5);
    CHECK(wait_for(rt, [&] { return t.count->get_number() == 5; }));     // (the tag shows what the server holds again)
    write_notices_clear();
}

// ================================================================ reliability

TEST_CASE("opcua_client: the server goes away and comes back")
{
    Runtime rt;
    Tags t(rt);
    auto server = std::make_unique<TestServer>(ServerOptions{ nullptr, false, false });
    const uint16_t port = server->port;
    json cfg = base_cfg(*server);
    cfg["security"] = "none";
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1; }));
    server.reset();
    CHECK(wait_for(rt, [&] { return t.online->get_number() == 0; }));
    // the same port again
    s_port = port;
    server = std::make_unique<TestServer>(ServerOptions{ nullptr, false, false });
    REQUIRE(server->port == port);
    server->set("Temp", 55.0, UA_TYPES_DOUBLE);
    CHECK(wait_for(rt, [&] { return t.online->get_number() == 1 && t.temp->get_number() == 55; }, 15000));
}

TEST_CASE("opcua_client: no server: the driver stops quickly; a bad configuration is refused")
{
    Runtime rt;
    rt.tag("online", TagType::Bool, 0);
    REQUIRE(start(rt, json{ { "type", "opcua_client" }, { "endpoint", "opc.tcp://127.0.0.1:1" }, { "security", "none" } }) == 1);
    sleep_ms(300);
    const uint32_t t0 = millis();
    rt.drivers.stop_all();
    CHECK(millis() - t0 < 1000);
    CHECK(start(rt, json{ { "type", "opcua_client" }, { "endpoint", "http://x" } }) == 0);
    CHECK(start(rt, json{ { "type", "opcua_client" }, { "endpoint", "opc.tcp://x:4840" }, { "security", "maybe" } }) == 0);
    CHECK(start(rt, json{ { "type", "opcua_client" }, { "endpoint", "opc.tcp://x:4840" }, { "server_cert", "a.der" }, { "cert_file", "c.der" } }) == 0);
}

TEST_CASE("opcua_client: without cert_file the device makes its certificate once, in pki/own")
{
    LogCapture log;
    TestServer server({ "server", true, false, true });   // (the device's new certificate is not known to it)
    Runtime rt;
    const hmltest::TempDir tmp("hml_opcua_client");
    const fs::path dir = tmp.path();
    json pj = {
        { "tags", json::array({ json{ { "name", "temp" }, { "type", "float" } }, json{ { "name", "online" }, { "type", "bool" } } }) },
        { "key_management", json{ { "enabled", false } } },
        { "drivers", json::array({ json{ { "type", "opcua_client" }, { "endpoint", server.url() }, { "server_cert", "server.der" },
                                         { "status_tag", "online" }, { "publish_ms", 50 }, { "reconnect_ms", 100 },
                                         { "map", json::array({ json{ { "tag", "temp" }, { "node", server.node("Temp") } } }) } } }) } };
    { std::ofstream f(dir / "project.json"); f << pj.dump(); }
    fs::copy_file(fs::u8path(asset("server.der")), dir / "server.der");         // (a file of the project)
    static const bool registered = [] { drivers().register_builtins(); return true; }();   // (main() does this for the runtime)
    (void)registered;
    {
        Project& p = project();                          // (the driver finds pki/ through project())
        REQUIRE(p.load((dir / "project.json").generic_string()));
        REQUIRE(p.start_drivers() == 1);
        set_log_sink(capture);
        CHECK(wait_for(rt, [&] { return tags().find("online")->get_number() == 1 && tags().find("temp")->get_number() == 21.5; }, 30000));
        CHECK(tags().find("temp")->get_number() == 21.5);
        drivers().stop_all();
        p.unload();
    }
    CHECK(fs::exists(dir / "pki" / "own" / "opcua_client.der"));
    CHECK(fs::exists(dir / "pki" / "own" / "opcua_client.key"));
    CHECK(log.has("making this device's certificate"));
    const auto first = read_file((dir / "pki" / "own" / "opcua_client.der").generic_string(), 1 << 20);
    {   // the next start uses the same one
        Project& p = project();
        REQUIRE(p.load((dir / "project.json").generic_string()));
        REQUIRE(p.start_drivers() == 1);
        sleep_ms(200);
        drivers().stop_all();
        p.unload();
    }
    CHECK(read_file((dir / "pki" / "own" / "opcua_client.der").generic_string(), 1 << 20) == first);
}

// ================================================================ a release the device refuses (issue #452, rule A)

TEST_CASE("opcua_client: rule A: the OFF of a held button that the server refuses is shown and not asked again" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1 && t.temp->get_number() == 21.5; }));
    hmltest::check_refused_release_is_shown_and_not_asked_again(rt, t.run, [&]() -> bool { return server.number("Run") == 1; },
                                                  [&](bool on) { server.writable("Run", !on); });
}

// The client says it is connected once its subscription is made, and reads the values of all its nodes then (read_all):
// until that read is done nothing is written and the values are greyed - also after a reconnect.
TEST_CASE("opcua_client: a reconnect is a start: nothing is written and the value is greyed until the nodes were read on the new connection (review 5 re-check, P3)" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    hmltest::LinkProxy proxy(server.port);
    Runtime rt;
    Tags t(rt);
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    cfg["endpoint"] = "opc.tcp://127.0.0.1:" + std::to_string(proxy.port());
    hmltest::check_reconnect_reads_first(rt, proxy, cfg, t.count, [&] { return server.number("Count"); },
                                         [&](double v) { server.set("Count", static_cast<UA_Int16>(v), UA_TYPES_INT16); }, 5, true, 150);
}

// ================================================================ a server that stops answering (review 5, Q3-4 / Q3-10)

namespace {
// the driver "plc" in drivers() (write_tag and the greyed look ask there), timeout_ms 1000; count and temp are its tags
Driver* start_plc(Runtime& rt, Tags& t, json cfg)
{
    cfg["security"] = "none";
    cfg["name"] = "plc";
    cfg["timeout_ms"] = 1000;
    t.count->set_device_driver("plc");
    t.temp->set_device_driver("plc");
    json arr = json::array({ cfg });
    drivers().register_builtins();
    REQUIRE(drivers().load(&arr) == 1);
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1 && t.temp->get_number() == 21.5 && t.count->get_number() == 5; }));
    REQUIRE(rt.wait_writable());
    return drivers().all().at(0);
}
struct StopDrivers { ~StopDrivers() { drivers().stop_all(); write_notices_clear(); } };
bool notice(const char* tag, WriteProblem p)
{
    for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == tag && n.why == p) return true;
    return false;
}
} // namespace

TEST_CASE("opcua_client: a server that stops answering while TCP stays is a lost connection within timeout_ms; back, the nodes are read first" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    Driver* d = start_plc(rt, t, base_cfg(server));
    const uint64_t e0 = d->link_epoch();

    // the server hangs: no answer, the TCP connection stays open. Before #479: values shown as good, the status tag 1,
    // for 13 s and more - nothing told the client (the subscription waits, open62541 waits); now its keep-alive is missed
    server.pause(true);
    const uint32_t t0 = millis();
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0 && t.online->get_number() == 0; }, 6000));
    const uint32_t took = millis() - t0;
    MESSAGE("lost after " << took << " ms (timeout_ms 1000: a keep-alive at least every second)");
    CHECK(took < 2500);
    CHECK(tag_device_offline(*t.temp));                               // greyed: not shown as the server's
    CHECK(tag_device_offline(*t.count));
    CHECK_FALSE(d->takes_writes());

    // meanwhile another station changes a value; the server answers again: connected anew, and the value read before
    // anything is written (#473) - the status tag 1 only then
    server.set("Count", static_cast<UA_Int16>(50), UA_TYPES_INT16);
    server.pause(false);
    REQUIRE(wait_for(rt, [&] { return d->link_epoch() > e0 && d->link_read() && t.online->get_number() == 1; }, 15000));
    CHECK(wait_for(rt, [&] { return t.count->get_number() == 50; }));
    CHECK_FALSE(tag_device_offline(*t.count));
    REQUIRE(rt.wait_writable());
    t.count->set_number(51, nullptr);
    CHECK(wait_for(rt, [&] { return server.number("Count") == 51; }));
}

TEST_CASE("opcua_client: a write the server does not answer is no answer, not a refusal - the value is not shown as the server's" * doctest::test_suite("safety"))
{
    LogCapture log;
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    Driver* d = start_plc(rt, t, base_cfg(server));
    write_notices_clear();

    server.pause(true);
    t.count->set_number(7, nullptr);                                // (sent before the client knows: it waits timeout_ms)
    REQUIRE(wait_for(rt, [&] { return notice("count", WriteProblem::NoAnswer); }, 6000));
    CHECK_FALSE(notice("count", WriteProblem::Refused));           // (before: "refused by the device" - BadTimeout taken as an answer)
    // (said by the flow as the connection is given up - just after the write was told "no answer")
    CHECK(wait_for(rt, [&] { return log.has("no answer (BadTimeout)"); }, 2000));
    CHECK_FALSE(log.has("not written: the server answered BadTimeout"));
    // the 7 the tag showed is not the server's: no value / greyed (the connection is lost too), never shown as good
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0; }, 4000));
    CHECK((t.count->device_refused() || tag_device_offline(*t.count)));
    CHECK(t.online->get_number() == 0);

    // the server goes on: it may have done the write that waited - after the reconnect the tag shows what it holds
    server.pause(false);
    REQUIRE(wait_for(rt, [&] { return d->link_read() && t.online->get_number() == 1; }, 15000));
    CHECK(wait_for(rt, [&] { return t.count->get_number() == server.number("Count"); }));
    MESSAGE("the server holds " << server.number("Count") << " after it went on");
    CHECK_FALSE(tag_device_offline(*t.count));
}

TEST_CASE("opcua_client: a refusal of the server is a refusal (BadNotWritable): the connection stays, the tag shows the server's value")
{
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    Driver* d = start_plc(rt, t, base_cfg(server));
    const uint64_t e0 = d->link_epoch();
    write_notices_clear();
    server.writable("Count", false);
    t.count->set_number(9, nullptr);
    REQUIRE(wait_for(rt, [&] { return notice("count", WriteProblem::Refused); }));
    CHECK_FALSE(notice("count", WriteProblem::NoAnswer));
    CHECK(wait_for(rt, [&] { return t.count->get_number() == 5; }));
    CHECK(d->link_state() == 1);
    CHECK(d->link_epoch() == e0);                                  // (not made again)
}

TEST_CASE("opcua_client: a server that takes the connection and closes it - tried again after reconnect_ms, not hundreds of times a second (review 5, Q3-10)")
{
    TestServer server({ nullptr, false, false });
    hmltest::LinkProxy proxy(server.port);
    proxy.close_at_accept(true);
    Runtime rt;
    Tags t(rt);
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    cfg["endpoint"] = "opc.tcp://127.0.0.1:" + std::to_string(proxy.port());
    cfg["reconnect_ms"] = 300;
    REQUIRE(start(rt, cfg) == 1);
    wait_for(rt, [] { return false; }, 2500);
    const int tries = proxy.accepted();
    MESSAGE(tries << " connections in 2.5 s (reconnect_ms 300, doubling)");
    CHECK(tries >= 2);
    CHECK(tries <= 10);                                            // (2 a try - open62541 opens the next one before it gives up; before: about 230 a second)
    CHECK(t.online->get_number() == 0);
    // it connects when the server is there again
    proxy.close_at_accept(false);
    CHECK(wait_for(rt, [&] { return t.online->get_number() == 1 && t.temp->get_number() == 21.5; }, 15000));
}

// A gateway server (Tsukuraku's opcua_server, a Modbus / S7 gateway) answers BadNoCommunication for a node whose device
// behind it is away. That is the server's answer about that node, not a lost connection: before, the client took it as
// one (UA_Client_writeValueAttribute folds the request's status and the node's into one code) and dropped and made its
// session again at every write - a heartbeat every beat: every tag greyed, a session left on the server each time (review 5,
// Q4-3). 0.10.0 refused the write and kept the connection; so again.
TEST_CASE("opcua_client: a gateway's BadNoCommunication for one node is that node's refusal - the connection and the other tags stay (review 5, Q4-3)" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    Tag* gate = rt.tag("gate", TagType::Int, 0);
    gate->set_device_driver("plc");
    StopDrivers stop;
    json cfg = base_cfg(server);
    cfg["map"].push_back(json{ { "tag", "gate" }, { "node", server.node("Gate") }, { "access", "rw" } });
    Driver* d = start_plc(rt, t, cfg);
    REQUIRE(wait_for(rt, [&] { return gate->get_number() == 3; }));
    const uint64_t e0 = d->link_epoch();
    const size_t sessions0 = server.sessions();
    write_notices_clear();

    // the device behind the gateway goes: the node's value is not known (greyed), the others are the server's as before
    server.gate_away(true);
    CHECK(wait_for(rt, [&] { return gate->device_refused(); }));
    for(int i = 0; i < 3; i++) {                                    // (as a heartbeat: again and again)
        REQUIRE(rt.wait_writable());
        gate->set_number(10 + i, nullptr);
        REQUIRE(wait_for(rt, [&] { return notice("gate", WriteProblem::Refused); }));
        write_notices_clear();
    }
    wait_for(rt, [] { return false; }, 500);
    CHECK_FALSE(notice("gate", WriteProblem::NoAnswer));
    CHECK(d->link_epoch() == e0);                                   // (not made again - before: a new session at every write)
    CHECK(d->link_state() == 1);
    CHECK(t.online->get_number() == 1);
    CHECK_FALSE(tag_device_offline(*t.temp));
    CHECK_FALSE(t.temp->device_refused());
    CHECK(server.sessions() == sessions0);
    // the other nodes are written as before
    t.count->set_number(6, nullptr);
    CHECK(wait_for(rt, [&] { return server.number("Count") == 6; }));

    // back: the node's value again, and it takes writes
    server.gate_away(false);
    CHECK(wait_for(rt, [&] { return !gate->device_refused() && gate->get_number() == 3; }));
    REQUIRE(rt.wait_writable());
    gate->set_number(42, nullptr);
    CHECK(wait_for(rt, [&] { return server.gate_value() == 42; }));
    CHECK(d->link_epoch() == e0);
}

// Every lost connection leaves its session on the server: the channel is gone, the server cannot know that the client is,
// and keeps it for the session timeout the client asked for - open62541's default 20 min. Tsukuraku's opcua_server takes
// 20 sessions: after 20 losses nobody could connect (review 5, Q4-2). The client asks for 4 x timeout_ms, at least 10 s: a
// lost session goes soon; a live one is kept (its Publish requests, answered at least every timeout_ms).
TEST_CASE("opcua_client: a lost connection's session goes from the server soon (the client asks for a short session timeout); a live one stays (review 5, Q4-2)" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    hmltest::LinkProxy proxy(server.port);
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    json cfg = base_cfg(server);
    cfg["endpoint"] = "opc.tcp://127.0.0.1:" + std::to_string(proxy.port());
    Driver* d = start_plc(rt, t, cfg);                              // (timeout_ms 1000: session timeout 10 s)
    REQUIRE(server.sessions() == 1);
    for(int i = 0; i < 3; i++) {                                    // the link goes 3 times: 3 sessions left on the server
        const uint64_t e = d->link_epoch();
        proxy.away(true);
        REQUIRE(wait_for(rt, [&] { return d->link_state() == 0; }, 5000));
        proxy.away(false);
        REQUIRE(wait_for(rt, [&] { return d->link_epoch() > e && d->link_state() == 1 && t.online->get_number() == 1; }, 15000));
    }
    const uint32_t t0 = millis();
    MESSAGE(server.sessions() << " sessions on the server after 3 losses");
    REQUIRE(server.sessions() >= 2);                               // (4 here: open62541 does not take a session over to a new channel)
    // they go within the session timeout (10 s, and the server's look every second or so); before: 20 min
    const uint64_t e1 = d->link_epoch();
    CHECK(wait_for(rt, [&] { return server.sessions() == 1; }, 16000));
    MESSAGE("down to 1 after " << (millis() - t0) << " ms");
    // the live one stays - more than its session timeout, without a write or a change of a value
    wait_for(rt, [&] { return millis() - t0 > 13000; }, 16000);
    CHECK(server.sessions() == 1);
    CHECK(d->link_epoch() == e1);
    CHECK(d->link_state() == 1);
    t.count->set_number(8, nullptr);
    CHECK(wait_for(rt, [&] { return server.number("Count") == 8; }));
}

// ================================================================ the common connection flow (#483): keep-alive, first values, writes

namespace {
// OPC UA binary over TCP without security: a message is a chunk "MSGF" with its length at 4; the body of a response
// starts at 24 (after the channel id, the token, the sequence number and the request id) with its type id - a
// PublishResponse: the four-byte node id 829.
uint32_t le32(const std::string& f, size_t at)
{
    return static_cast<uint32_t>(static_cast<uint8_t>(f[at])) | static_cast<uint32_t>(static_cast<uint8_t>(f[at + 1])) << 8 |
           static_cast<uint32_t>(static_cast<uint8_t>(f[at + 2])) << 16 | static_cast<uint32_t>(static_cast<uint8_t>(f[at + 3])) << 24;
}
size_t ua_frame(const std::string& b)
{
    if(b.size() < 8) return 0;
    const uint32_t n = le32(b, 4);
    return n >= 8 ? n : b.size();
}
bool ua_publish_response(const std::string& f)
{
    return f.size() >= 28 && f.compare(0, 3, "MSG") == 0 && static_cast<uint8_t>(f[24]) == 0x01 && f[25] == 0 && (le32(f, 24) >> 16) == 829;
}
// A PublishResponse with notifications made a keep-alive (true: it had some). A message cannot be left out: the secure
// channel counts them (a gap is BadSecurityChecksFailed). ResponseHeader: timestamp, handle, result (28 .. 44), no
// diagnostics (a 0 mask), no string table, no additional header (two-byte null node id, no body); subscription id; the
// available sequence numbers; moreNotifications; the NotificationMessage: sequence number, publish time, the
// notifications - cut there, with no notification, no result and no diagnostic after.
bool ua_values_to_keepalive(std::string& f)
{
    if(!ua_publish_response(f) || f.size() < 60 || f[44] != 0) return false;
    const int32_t strings = static_cast<int32_t>(le32(f, 45));
    if(strings > 0 || f[49] != 0 || f[50] != 0 || f[51] != 0) return false;
    const int32_t avail = static_cast<int32_t>(le32(f, 56));
    const size_t at = 60 + 4 * static_cast<size_t>(avail > 0 ? avail : 0) + 1 + 4 + 8;
    if(f.size() < at + 4 || static_cast<int32_t>(le32(f, at)) <= 0) return false;
    f.resize(at);
    f.append(std::string(12, '\0'));                               // (no notification, no result, no diagnostic)
    const uint32_t n = static_cast<uint32_t>(f.size());
    for(int k = 0; k < 4; k++) f[4 + static_cast<size_t>(k)] = static_cast<char>((n >> (8 * k)) & 0xFF);
    return true;
}
} // namespace

// Q4-4 (review 5): a server that stops publishing - its subscription is stuck - but still answers every read and write.
// #479 asked the server's state every timeout_ms / 4: answered, so the values stayed "good" while nothing came. The
// keep-alive of the subscription is what says that the server is there (#483): it is due at least every timeout_ms.
TEST_CASE("opcua_client: a server that stops publishing but answers reads is a lost connection within about timeout_ms (keep-alive, #483; review 5, Q4-4)" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    hmltest::LinkProxy proxy(server.port);
    std::atomic<bool> swallow{ false };
    proxy.filter_answers(ua_frame, [&](std::string& f) { return swallow && ua_publish_response(f); });
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    json cfg = base_cfg(server);
    cfg["endpoint"] = "opc.tcp://127.0.0.1:" + std::to_string(proxy.port());
    Driver* d = start_plc(rt, t, cfg);                              // (timeout_ms 1000)
    const uint64_t e0 = d->link_epoch();

    swallow = true;                                                 // no data change, no keep-alive any more; reads, writes answered
    const uint32_t t0 = millis();
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0 && t.online->get_number() == 0; }, 8000));
    const uint32_t took = millis() - t0;
    MESSAGE("lost after " << took << " ms (timeout_ms 1000)");
    CHECK(took < 2500);
    CHECK(tag_device_offline(*t.temp));

    // it publishes again: connected anew, read, written
    swallow = false;
    REQUIRE(wait_for(rt, [&] { return d->link_epoch() > e0 && d->link_read() && t.online->get_number() == 1; }, 15000));
    server.set("Temp", 33.0, UA_TYPES_DOUBLE);
    CHECK(wait_for(rt, [&] { return t.temp->get_number() == 33.0; }));
    REQUIRE(rt.wait_writable());
    t.count->set_number(12, nullptr);
    CHECK(wait_for(rt, [&] { return server.number("Count") == 12; }));
}

// maxKeepAliveCount = ceil(timeout_ms / publish_ms): a longer publish_ms asks for fewer intervals - the server still says
// it is there at least every timeout_ms (here 2 x 600 ms; given up after (2 + 1) x 600 ms + 0.1 s); open62541's default
// (10 intervals) would have waited 6 s and more. A server with nothing to send is not taken for a lost one.
TEST_CASE("opcua_client: with a long publish_ms a quiet server stays connected and a hang is still seen within about timeout_ms (#483)" * doctest::test_suite("safety"))
{
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    json cfg = base_cfg(server);
    cfg["publish_ms"] = 600;
    Driver* d = start_plc(rt, t, cfg);                              // (timeout_ms 1000: a keep-alive every 1.2 s at the longest)
    const uint64_t e0 = d->link_epoch();
    wait_for(rt, [] { return false; }, 4000);                        // nothing changes on the server
    CHECK(d->link_state() == 1);
    CHECK(d->link_epoch() == e0);
    CHECK(t.online->get_number() == 1);
    CHECK_FALSE(tag_device_offline(*t.temp));

    server.pause(true);
    const uint32_t t0 = millis();
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0 && t.online->get_number() == 0; }, 8000));
    const uint32_t took = millis() - t0;
    MESSAGE("lost after " << took << " ms (publish_ms 600, timeout_ms 1000)");
    CHECK(took < 2500);                                             // (at most 1.9 s after the last keep-alive)
    server.pause(false);
    CHECK(wait_for(rt, [&] { return d->link_epoch() > e0 && d->link_read() && t.online->get_number() == 1; }, 15000));
}

// The nodes count as read on a connection when every monitored item delivered its first value (the server sends it once
// the item is made) - not at a Read of their own (read_all, before #483). Until then: connected, nothing written, the
// status tag 0. A server that sends a keep-alive before every first value has come: the rest is read.
TEST_CASE("opcua_client: the nodes are read when every monitored item delivered its first value; a keep-alive before that reads the rest (#483)" * doctest::test_suite("safety"))
{
    LogCapture log;
    TestServer server({ nullptr, false, false });
    hmltest::LinkProxy proxy(server.port);
    enum class Swallow { None, All, Values };
    std::atomic<Swallow> swallow{ Swallow::All };
    proxy.filter_answers(ua_frame, [&](std::string& f) {
        if(swallow == Swallow::All) return ua_publish_response(f);
        if(swallow == Swallow::Values) ua_values_to_keepalive(f);    // (passed on as a keep-alive)
        return false;
    });
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    cfg["name"] = "plc";
    cfg["timeout_ms"] = 1000;
    cfg["endpoint"] = "opc.tcp://127.0.0.1:" + std::to_string(proxy.port());
    t.count->set_device_driver("plc");
    json arr = json::array({ cfg });
    drivers().register_builtins();
    REQUIRE(drivers().load(&arr) == 1);
    Driver* d = drivers().all().at(0);

    // no publish answered: the session and the subscription are there, the values are not
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 1; }));
    wait_for(rt, [] { return false; }, 300);
    CHECK_FALSE(d->link_read());
    CHECK(t.online->get_number() == 0);
    CHECK_FALSE(d->takes_writes());
    CHECK(t.temp->get_number() == 0);
    // ... and no keep-alive either: a server that does not answer
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0; }, 5000));

    // keep-alives, but the values do not come: read once a keep-alive says there is nothing more
    swallow = Swallow::Values;
    REQUIRE(wait_for(rt, [&] { return d->link_read() && t.online->get_number() == 1; }, 15000));
    CHECK(t.temp->get_number() == 21.5);
    CHECK(t.count->get_number() == 5);
    CHECK(t.name->get().str == "a");
    CHECK(t.big->get_number() == 1);
    CHECK(log.has("the server sent a keep-alive before the first value of 5 node(s)"));

    // as a server should: the values come with the first publish - read on the connection then, all of them
    const uint64_t e1 = d->link_epoch();
    server.set("Temp", 22.5, UA_TYPES_DOUBLE);
    server.set("Big", static_cast<UA_Int32>(7), UA_TYPES_INT32);
    swallow = Swallow::None;
    proxy.away(true);
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0; }, 5000));
    proxy.away(false);
    bool all_there = false;
    REQUIRE(wait_for(rt, [&] {
        if(d->link_epoch() <= e1 || t.online->get_number() != 1) return false;
        all_there = t.temp->get_number() == 22.5 && t.big->get_number() == 7 && t.count->get_number() == 5;
        return true;
    }, 15000));
    CHECK(all_there);                                               // (when the status tag says 1, every value is the server's)
}

// Writes are FlowDriver's: one waiting goes out before the next pump of the client's event loop (at most 20 ms), not
// with the next publish; the value is read back after it (the subscription sends changes only - #489).
TEST_CASE("opcua_client: a write goes out at once, not with the next publish, and the tag shows the value read back (#483, #489)")
{
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    StopDrivers stop;
    json cfg = base_cfg(server);
    cfg["publish_ms"] = 3000;
    Driver* d = start_plc(rt, t, cfg);
    const uint64_t e0 = d->link_epoch();
    for(int i = 0; i < 5; i++) {
        const uint32_t t0 = millis();
        t.count->set_number(20 + i, nullptr);
        REQUIRE(wait_for(rt, [&] { return server.number("Count") == 20 + i && t.count->get_number() == 20 + i; }, 2000));
        const uint32_t took = millis() - t0;
        CHECK(took < 500);                                          // (the next publish: up to 3 s away)
        if(i == 0) MESSAGE("written and shown after " << took << " ms (publish_ms 3000)");
    }
    // a value the server keeps (no change, nothing published): the tag shows it at once, read back
    write_notices_clear();
    server.writable("Count", false);
    t.count->set_number(99, nullptr);
    CHECK(wait_for(rt, [&] { return notice("count", WriteProblem::Refused); }, 2000));
    CHECK(wait_for(rt, [&] { return t.count->get_number() == 24; }, 500));
    CHECK(d->link_epoch() == e0);
}

#endif

// inc / dec / toggle are read-modify-write (#531): the node's value is read when the request's turn comes
TEST_CASE("opcua_client: inc / dec / toggle read the node first - three quick presses count three, a Boolean toggled twice is back (#531)")
{
    TestServer server({ nullptr, false, false });
    Runtime rt;
    Tags t(rt);
    json cfg = base_cfg(server);
    cfg["security"] = "none";
    json arr = json::array({ cfg });
    drivers().register_builtins();
    REQUIRE(drivers().load(&arr) == 1);
    for(Tag* x : { t.count, t.run }) x->set_device_driver("opcua_client");
    REQUIRE(wait_for(rt, [&] { return t.online->get_number() == 1 && t.count->get_number() == 5; }));
    REQUIRE(rt.wait_writable());
    auto press = [&](Tag* x, const WriteInput& in) { CHECK(write_tag(*x, in, { WriteFrom::Action }).ok()); rt.pump(); };
    for(int i = 0; i < 3; i++) press(t.count, WriteInput::add(1));
    press(t.count, WriteInput::add(-10));
    press(t.run, WriteInput::toggle());
    press(t.run, WriteInput::toggle());
    press(t.run, WriteInput::toggle());
    CHECK(wait_for(rt, [&] { return server.number("Count") == -2 && server.number("Run") == 1; }));
    CHECK(wait_for(rt, [&] { return t.count->get_number() == -2; }));
}
