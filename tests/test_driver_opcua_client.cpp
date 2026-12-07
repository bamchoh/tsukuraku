// OPC UA client driver: against an open62541 server in the same process, without security and
// with Sign & Encrypt (test certificates in tests/assets/opcua). Grouped by ISO/IEC 25010
// characteristic.
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "reconnect_read_first.hpp"
#include "refused_release.hpp"
#include "project.hpp"
#include "tag.hpp"
#include "util.hpp"
#include "write_watch.hpp"
#include "link_proxy.hpp"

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
        return UA_Server_run_startup(server_) == UA_STATUSCODE_GOOD;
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
    std::atomic<bool> running_{ false }, paused_{ false }, idle_{ false };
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
    const fs::path dir = fs::temp_directory_path() / ("hml_opcua_client_" + std::to_string(millis()));
    fs::create_directories(dir);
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
    std::error_code ec;
    fs::remove_all(dir, ec);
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

    // the server hangs: no answer, the TCP connection stays open. Before: values shown as good, the status tag 1, for
    // 13 s and more - nothing told the client (the subscription waits, open62541 waits)
    server.pause(true);
    const uint32_t t0 = millis();
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0 && t.online->get_number() == 0; }, 6000));
    const uint32_t took = millis() - t0;
    MESSAGE("lost after " << took << " ms (timeout_ms 1000, asked every 250 ms)");
    CHECK(took < 2500);
    CHECK(tag_feed_offline(*t.temp));                               // greyed: not shown as the server's
    CHECK(tag_feed_offline(*t.count));
    CHECK_FALSE(d->takes_writes());

    // meanwhile another station changes a value; the server answers again: connected anew, and the value read before
    // anything is written (#473) - the status tag 1 only then
    server.set("Count", static_cast<UA_Int16>(50), UA_TYPES_INT16);
    server.pause(false);
    REQUIRE(wait_for(rt, [&] { return d->link_epoch() > e0 && d->link_read() && t.online->get_number() == 1; }, 15000));
    CHECK(wait_for(rt, [&] { return t.count->get_number() == 50; }));
    CHECK_FALSE(tag_feed_offline(*t.count));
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
    CHECK(log.has("no answer (BadTimeout)"));
    CHECK_FALSE(log.has("not written: the server answered BadTimeout"));
    // the 7 the tag showed is not the server's: no value / greyed (the connection is lost too), never shown as good
    REQUIRE(wait_for(rt, [&] { return d->link_state() == 0; }, 4000));
    CHECK((t.count->device_refused() || tag_feed_offline(*t.count)));
    CHECK(t.online->get_number() == 0);

    // the server goes on: it may have done the write that waited - after the reconnect the tag shows what it holds
    server.pause(false);
    REQUIRE(wait_for(rt, [&] { return d->link_read() && t.online->get_number() == 1; }, 15000));
    CHECK(wait_for(rt, [&] { return t.count->get_number() == server.number("Count"); }));
    MESSAGE("the server holds " << server.number("Count") << " after it went on");
    CHECK_FALSE(tag_feed_offline(*t.count));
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

#endif
