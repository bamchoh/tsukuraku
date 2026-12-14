// OPC UA server driver tests: start the driver on a local port and talk to it with the
// open62541 client API that ships in the same library.
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "util.hpp"

#if defined(HML_WITH_OPCUA)

#if defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include <open62541/client.h>
#include <open62541/client_config_default.h>
#include <open62541/client_highlevel.h>
#include <open62541/plugin/log_stdout.h>
#if defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <thread>
#include <memory>
#include <optional>
#include "driver.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "temp_dir.hpp"
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include <mbedtls/net_sockets.h>

using namespace hml;
using hmltest::Runtime;

namespace {

// Ports are picked from a private range and advanced when one is busy. (Below 32768: on Linux the
// ports 32768 .. 60999 are given to clients, so a connection of another test could hold one.)
uint16_t s_next_port = static_cast<uint16_t>(24000 + (millis() % 500));

// Start an opcua_server driver, trying a few ports. Returns the port or 0.
uint16_t start_opcua(Runtime& rt, json cfg)
{
    for(int attempt = 0; attempt < 5; attempt++) {
        uint16_t port = s_next_port++;
        cfg["type"] = "opcua_server";
        if(!cfg.contains("security") && !cfg.contains("cert_file")) {                           // (a plain client; the secure ones: below)
            cfg["security"] = "none";
            if(!cfg.contains("allow_insecure_write")) cfg["allow_insecure_write"] = true;       // (and its writes: asked for)
        }
        cfg["port"] = port;
        json arr = json::array({ cfg });
        if(rt.drivers.load(&arr) == 1) return port;
    }
    return 0;
}

// A client that only logs warnings (the default INFO logger prints every state change).
UA_Client* quiet_client()
{
    UA_Client* c = UA_Client_new();
    UA_ClientConfig* cfg = UA_Client_getConfig(c);
    cfg->logging = UA_Log_Stdout_new(UA_LOGLEVEL_WARNING);   // set before setDefault(), which keeps an existing logger
    UA_ClientConfig_setDefault(cfg);
    return c;
}

struct Client {
    UA_Client* c = nullptr;
    UA_UInt16  ns = 0;

    explicit Client(uint16_t port, const char* ns_uri = "urn:hml:runtime")
    {
        c = quiet_client();
        std::string url = "opc.tcp://127.0.0.1:" + std::to_string(port);
        UA_StatusCode rc = UA_Client_connect(c, url.c_str());
        REQUIRE_MESSAGE(rc == UA_STATUSCODE_GOOD, UA_StatusCode_name(rc));
        UA_String uri = UA_STRING(const_cast<char*>(ns_uri));
        rc = UA_Client_NamespaceGetIndex(c, &uri, &ns);
        REQUIRE_MESSAGE(rc == UA_STATUSCODE_GOOD, UA_StatusCode_name(rc));
    }
    ~Client()
    {
        UA_Client_disconnect(c);
        UA_Client_delete(c);
    }

    UA_NodeId node(const char* name) const { return UA_NODEID_STRING(ns, const_cast<char*>(name)); }

    // Read a scalar; returns the status, and the value through the out-params when it matches the type.
    UA_StatusCode read(const char* name, UA_Variant* out) { UA_Variant_init(out); return UA_Client_readValueAttribute(c, node(name), out); }

    template <class T>
    UA_StatusCode write(const char* name, T value, const UA_DataType* type)
    {
        UA_Variant v;
        UA_Variant_init(&v);
        UA_Variant_setScalar(&v, &value, type);
        return served([&] { return UA_Client_writeValueAttribute(c, node(name), &v); });
    }

    // A write: the server's callback waits for the UI thread - this one - to write it (network_writes.hpp): the client
    // asks from another thread while this one runs the queue, as the main loop does
    static UA_StatusCode served(const std::function<UA_StatusCode()>& call)
    {
        std::atomic<bool> done{ false };
        UA_StatusCode rc = UA_STATUSCODE_BADINTERNALERROR;
        std::thread asker([&] { rc = call(); done = true; });
        while(!done) { network_writes().run(); sleep_ms(1); }
        asker.join();
        return rc;
    }

    UA_StatusCode write_string(const char* name, const char* text)
    {
        UA_String s = UA_STRING(const_cast<char*>(text));
        return write(name, s, &UA_TYPES[UA_TYPES_STRING]);
    }

    std::string display_name(const char* name)
    {
        UA_LocalizedText t;
        UA_LocalizedText_init(&t);
        if(UA_Client_readDisplayNameAttribute(c, node(name), &t) != UA_STATUSCODE_GOOD) return "<error>";
        std::string out(reinterpret_cast<const char*>(t.text.data), t.text.length);
        UA_LocalizedText_clear(&t);
        return out;
    }
    std::string description(const char* name)
    {
        UA_LocalizedText t;
        UA_LocalizedText_init(&t);
        if(UA_Client_readDescriptionAttribute(c, node(name), &t) != UA_STATUSCODE_GOOD) return "<error>";
        std::string out(reinterpret_cast<const char*>(t.text.data), t.text.length);
        UA_LocalizedText_clear(&t);
        return out;
    }
};

template <class T>
bool scalar_is(const UA_Variant& v, const UA_DataType* type, T expected)
{
    if(!UA_Variant_isScalar(&v) || v.type != type) return false;
    return *static_cast<const T*>(v.data) == expected;
}

} // namespace

TEST_CASE("opcua: tags are published with the matching data types and read live")
{
    Runtime rt;
    Tag* b = rt.tag("b", TagType::Bool, 1);
    Tag* i = rt.tag("i", TagType::Int, 42);
    Tag* f = rt.tag("f", TagType::Float, 2.5);
    Tag* s = rt.tag("s", std::string("hello"));
    uint16_t port = start_opcua(rt, json::object());
    REQUIRE(port != 0);

    Client cl(port);
    CHECK(cl.ns >= 2);
    UA_Variant v;

    REQUIRE(cl.read("b", &v) == UA_STATUSCODE_GOOD);
    CHECK(scalar_is<UA_Boolean>(v, &UA_TYPES[UA_TYPES_BOOLEAN], true));
    UA_Variant_clear(&v);

    REQUIRE(cl.read("i", &v) == UA_STATUSCODE_GOOD);
    CHECK(scalar_is<UA_Int64>(v, &UA_TYPES[UA_TYPES_INT64], 42));
    UA_Variant_clear(&v);

    REQUIRE(cl.read("f", &v) == UA_STATUSCODE_GOOD);
    CHECK(scalar_is<UA_Double>(v, &UA_TYPES[UA_TYPES_DOUBLE], 2.5));
    UA_Variant_clear(&v);

    REQUIRE(cl.read("s", &v) == UA_STATUSCODE_GOOD);
    REQUIRE(v.type == &UA_TYPES[UA_TYPES_STRING]);
    {
        const UA_String* str = static_cast<const UA_String*>(v.data);
        CHECK(std::string(reinterpret_cast<const char*>(str->data), str->length) == "hello");
    }
    UA_Variant_clear(&v);

    SUBCASE("reads follow the tag store") {
        b->set_number(0, nullptr);
        i->set_number(-7, nullptr);
        f->set_number(-0.25, nullptr);
        s->set_string("", nullptr);
        REQUIRE(cl.read("i", &v) == UA_STATUSCODE_GOOD);
        CHECK(scalar_is<UA_Int64>(v, &UA_TYPES[UA_TYPES_INT64], -7));
        UA_Variant_clear(&v);
        REQUIRE(cl.read("f", &v) == UA_STATUSCODE_GOOD);
        CHECK(scalar_is<UA_Double>(v, &UA_TYPES[UA_TYPES_DOUBLE], -0.25));
        UA_Variant_clear(&v);
        REQUIRE(cl.read("b", &v) == UA_STATUSCODE_GOOD);
        CHECK(scalar_is<UA_Boolean>(v, &UA_TYPES[UA_TYPES_BOOLEAN], false));
        UA_Variant_clear(&v);
        REQUIRE(cl.read("s", &v) == UA_STATUSCODE_GOOD);
        CHECK(static_cast<const UA_String*>(v.data)->length == 0);
        UA_Variant_clear(&v);
    }
    SUBCASE("display name, description and the folder node") {
        CHECK(cl.display_name("f") == "f");
        CHECK(cl.description("f") == "float");
        CHECK(cl.description("i") == "int");
        CHECK(cl.description("b") == "bool");
        CHECK(cl.description("s") == "string");
        CHECK(cl.display_name("Tsukuraku") == "Tsukuraku");   // default folder
    }
    SUBCASE("unknown nodes") {
        CHECK(cl.read("nope", &v) == UA_STATUSCODE_BADNODEIDUNKNOWN);
        UA_Variant_clear(&v);
    }
}

// One read with both time stamps (TimestampsToReturn BOTH)
UA_DataValue read_stamped(Client& cl, const char* name)
{
    UA_ReadValueId id;
    UA_ReadValueId_init(&id);
    id.nodeId = cl.node(name);
    id.attributeId = UA_ATTRIBUTEID_VALUE;
    UA_ReadRequest req;
    UA_ReadRequest_init(&req);
    req.nodesToRead = &id;
    req.nodesToReadSize = 1;
    req.timestampsToReturn = UA_TIMESTAMPSTORETURN_BOTH;
    UA_ReadResponse res = UA_Client_Service_read(cl.c, req);
    UA_DataValue out;
    UA_DataValue_init(&out);
    if(res.responseHeader.serviceResult == UA_STATUSCODE_GOOD && res.resultsSize == 1) UA_DataValue_copy(&res.results[0], &out);
    UA_ReadResponse_clear(&res);
    return out;
}

TEST_CASE("opcua server: SourceTimestamp is when the value was read from the PLC, not when the client asks (#574)")
{
    Runtime rt;
    Tag* plc = rt.tag("plc", TagType::Int, 0);
    rt.tag("fresh", TagType::Int, 0);
    sleep_ms(20);
    uint16_t port = start_opcua(rt, json::object());
    REQUIRE(port != 0);
    Client cl(port);

    // the initial value: the time the tag was made, before the server started
    UA_DataValue a = read_stamped(cl, "fresh");
    CHECK(bool(a.hasValue));
    REQUIRE(bool(a.hasSourceTimestamp));
    REQUIRE(bool(a.hasServerTimestamp));
    CHECK(a.sourceTimestamp < a.serverTimestamp);
    CHECK(a.serverTimestamp - a.sourceTimestamp < 60 * UA_DATETIME_SEC);
    UA_DataValue_clear(&a);

    const UA_DateTime before = UA_DateTime_now();
    plc->set_number_from_device(5, &port);
    const UA_DateTime read_at = UA_DateTime_now();
    sleep_ms(300);
    UA_DataValue b = read_stamped(cl, "plc");
    REQUIRE(bool(b.hasSourceTimestamp));
    REQUIRE(bool(b.hasServerTimestamp));
    CHECK(b.sourceTimestamp >= before - 50 * UA_DATETIME_MSEC);      // (UA_DateTime_now may go in steps of 15 ms on Windows)
    CHECK(b.sourceTimestamp <= read_at + 50 * UA_DATETIME_MSEC);
    CHECK(b.serverTimestamp - b.sourceTimestamp >= 200 * UA_DATETIME_MSEC);     // (the value is older than the answer)

    // the same value read again from the PLC: confirmed now - the time moves on
    sleep_ms(50);
    plc->set_number_from_device(5, &port);
    UA_DataValue c = read_stamped(cl, "plc");
    REQUIRE(bool(c.hasSourceTimestamp));
    CHECK(c.sourceTimestamp > b.sourceTimestamp);
    UA_DataValue_clear(&b);
    UA_DataValue_clear(&c);

    // a change from the HMI side (a tag no device reads): the time of that change
    const UA_DateTime set_at = UA_DateTime_now();
    tags().find("fresh")->set_number(3, nullptr);
    UA_DataValue d = read_stamped(cl, "fresh");
    REQUIRE(bool(d.hasSourceTimestamp));
    CHECK(d.sourceTimestamp >= set_at - 50 * UA_DATETIME_MSEC);
    UA_DataValue_clear(&d);
}

namespace {
// a device driver the test connects and drops by hand (#713)
class StatusPlc final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    void up() { link_set(true); link_polled(); }
    void down() { link_set(false); }
};
} // namespace

TEST_CASE("opcua server: the status of a value says what the HMI knows of it - not Good when the screen greys it (#713)")
{
    Runtime rt;
    Tag* plc = rt.tag("plc", TagType::Int, 0);
    Tag* hmi = rt.tag("hmi", TagType::Int, 0);
    auto d = std::make_unique<StatusPlc>();
    StatusPlc* dev = d.get();
    dev->set_name("line");
    drivers().add(std::move(d));
    plc->set_device({ "line", true, true });
    plc->set_device_fed(true);
    uint16_t port = start_opcua(rt, json::object());
    REQUIRE(port != 0);
    Client cl(port);
    auto status = [&](const char* name) {
        UA_DataValue v = read_stamped(cl, name);
        const UA_StatusCode st = v.hasStatus ? v.status : UA_STATUSCODE_GOOD;
        CHECK(bool(v.hasValue));                                  // (the value is given all the same)
        UA_DataValue_clear(&v);
        return st;
    };
    CHECK(status("hmi") == UA_STATUSCODE_GOOD);                    // a tag of the HMI: always
    dev->up();
    CHECK(status("plc") == UA_STATUSCODE_BADWAITINGFORINITIALDATA);  // connected, not read yet
    plc->set_number_from_device(5, dev);
    CHECK(status("plc") == UA_STATUSCODE_GOOD);
    plc->set_device_refused(true);                                 // the PLC refuses the address
    CHECK(status("plc") == UA_STATUSCODE_BADDEVICEFAILURE);
    plc->set_number_from_device(6, dev);                           // (the next value takes it back)
    CHECK(status("plc") == UA_STATUSCODE_GOOD);
    dev->down();                                                   // the connection is gone: the last value read
    CHECK(status("plc") == UA_STATUSCODE_UNCERTAINLASTUSABLEVALUE);
    dev->up();
    CHECK(status("plc") == UA_STATUSCODE_GOOD);
    (void)hmi;
    drivers().stop_all();
}

TEST_CASE("opcua: client writes are coerced to the tag type")
{
    Runtime rt;
    Tag* b = rt.tag("b", TagType::Bool, 0);
    Tag* i = rt.tag("i", TagType::Int, 0, 0, 100);
    Tag* f = rt.tag("f", TagType::Float, 0);
    Tag* s = rt.tag("s", std::string(""));
    uint16_t port = start_opcua(rt, json::object());
    REQUIRE(port != 0);
    Client cl(port);

    CHECK(cl.write<UA_Boolean>("b", true, &UA_TYPES[UA_TYPES_BOOLEAN]) == UA_STATUSCODE_GOOD);
    CHECK(b->get_number() == doctest::Approx(1));

    CHECK(cl.write<UA_Int64>("i", 77, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_GOOD);
    CHECK(i->get_number() == doctest::Approx(77));
    // outside the limits of the tag: refused, said to the client (it was clamped to 100 and answered Good - review 4 SAF17)
    CHECK(cl.write<UA_Int64>("i", 500, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_BADOUTOFRANGE);
    CHECK(cl.write<UA_Int64>("i", -1, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_BADOUTOFRANGE);
    CHECK(i->get_number() == doctest::Approx(77));
    CHECK(cl.write<UA_Int64>("i", 100, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_GOOD);
    CHECK(i->get_number() == doctest::Approx(100));

    CHECK(cl.write<UA_Double>("f", 12.25, &UA_TYPES[UA_TYPES_DOUBLE]) == UA_STATUSCODE_GOOD);
    CHECK(f->get_number() == doctest::Approx(12.25));

    CHECK(cl.write_string("s", "from client") == UA_STATUSCODE_GOOD);
    CHECK(s->get().str == "from client");

    SUBCASE("only the node's exact data type is accepted, even among numeric types") {
        // open62541 validates the variant against the declared DataType before the data source
        // callback runs; Int32 -> Double, Float -> Int64 and friends are refused by the server.
        CHECK(cl.write<UA_Int32>("f", -3, &UA_TYPES[UA_TYPES_INT32]) == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(f->get_number() == doctest::Approx(12.25));
        CHECK(cl.write<UA_UInt16>("i", 9, &UA_TYPES[UA_TYPES_UINT16]) == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(cl.write<UA_Float>("i", 2.6f, &UA_TYPES[UA_TYPES_FLOAT]) == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(i->get_number() == doctest::Approx(100));
        CHECK(cl.write<UA_Byte>("b", 0, &UA_TYPES[UA_TYPES_BYTE]) == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(cl.write<UA_Double>("b", 0.5, &UA_TYPES[UA_TYPES_DOUBLE]) == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(b->get_number() == doctest::Approx(1));
    }
    SUBCASE("the server rejects values whose type does not match the node's data type") {
        // open62541 checks the variant against the declared DataType before calling the
        // data source, so text cannot be written to numeric nodes (and vice versa).
        CHECK(cl.write_string("f", "12.5") == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(f->get_number() == doctest::Approx(12.25));
        CHECK(cl.write_string("b", "true") == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(b->get_number() == doctest::Approx(1));
        CHECK(cl.write<UA_Double>("s", 2.5, &UA_TYPES[UA_TYPES_DOUBLE]) == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(s->get().str == "from client");
    }
    SUBCASE("unsupported value types are rejected") {
        UA_DateTime now = UA_DateTime_now();
        CHECK(cl.write<UA_DateTime>("f", now, &UA_TYPES[UA_TYPES_DATETIME]) == UA_STATUSCODE_BADTYPEMISMATCH);
        CHECK(f->get_number() == doctest::Approx(12.25));
    }
    SUBCASE("writes are visible to tag subscribers with a non-null source") {
        int hits = 0;
        const void* src = nullptr;
        f->subscribe(SubGroup::UI, [&](Tag&, const Value& v, const void* s_) { hits++; src = s_; CHECK(v.num == doctest::Approx(1)); });
        CHECK(cl.write<UA_Double>("f", 1, &UA_TYPES[UA_TYPES_DOUBLE]) == UA_STATUSCODE_GOOD);
        rt.pump();
        CHECK(hits == 1);
        CHECK(src != nullptr);
    }
}

TEST_CASE("opcua: an explicit tag list limits what is published and allows read-only nodes")
{
    Runtime rt;
    Tag* rw = rt.tag("rw", TagType::Int, 1);
    Tag* ro = rt.tag("ro", TagType::Int, 2);
    rt.tag("hidden", TagType::Int, 3);
    json cfg = json::parse(R"({ "namespace": "urn:test:ns", "folder": "Plant",
                                "tags": [ "rw", { "tag": "ro", "access": "ro" }, { "tag": "ghost" }, 42 ] })");
    uint16_t port = start_opcua(rt, cfg);
    REQUIRE(port != 0);
    Client cl(port, "urn:test:ns");
    UA_Variant v;

    REQUIRE(cl.read("rw", &v) == UA_STATUSCODE_GOOD);
    UA_Variant_clear(&v);
    REQUIRE(cl.read("ro", &v) == UA_STATUSCODE_GOOD);
    CHECK(scalar_is<UA_Int64>(v, &UA_TYPES[UA_TYPES_INT64], 2));
    UA_Variant_clear(&v);
    CHECK(cl.read("hidden", &v) == UA_STATUSCODE_BADNODEIDUNKNOWN);
    UA_Variant_clear(&v);
    CHECK(cl.display_name("Plant") == "Plant");
    CHECK(cl.display_name("Tsukuraku") == "<error>");             // (not the default folder)

    CHECK(cl.write<UA_Int64>("rw", 10, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_GOOD);
    CHECK(rw->get_number() == doctest::Approx(10));
    CHECK(cl.write<UA_Int64>("ro", 10, &UA_TYPES[UA_TYPES_INT64]) != UA_STATUSCODE_GOOD);
    CHECK(ro->get_number() == doctest::Approx(2));
}

TEST_CASE("opcua: the server stops cleanly and the port can be reused")
{
    Runtime rt;
    rt.tag("x", TagType::Int, 1);
    uint16_t port = start_opcua(rt, json::object());
    REQUIRE(port != 0);
    { Client cl(port); }
    rt.drivers.stop_all();

    UA_Client* c = quiet_client();
    std::string url = "opc.tcp://127.0.0.1:" + std::to_string(port);
    CHECK(UA_Client_connect(c, url.c_str()) != UA_STATUSCODE_GOOD);
    UA_Client_delete(c);

    json cfg = json{ { "type", "opcua_server" }, { "port", port }, { "security", "none" } };
    json arr = json::array({ cfg });
    CHECK(rt.drivers.load(&arr) == 1);
    { Client cl(port); UA_Variant v; CHECK(cl.read("x", &v) == UA_STATUSCODE_GOOD); UA_Variant_clear(&v); }
}

TEST_CASE("opcua: a port that another program holds is not taken (the server does not pretend to listen)")
{
    Runtime rt;
    rt.tag("x", TagType::Int, 1);
    // another program: a listening socket on IPv4 (open62541 would still bind IPv6 and call that a start)
    mbedtls_net_context other;
    mbedtls_net_init(&other);
    uint16_t port = 0;
    for(int attempt = 0; attempt < 10 && !port; attempt++) {
        const uint16_t p = s_next_port++;
        if(mbedtls_net_bind(&other, "127.0.0.1", std::to_string(p).c_str(), MBEDTLS_NET_PROTO_TCP) == 0) port = p;
    }
    REQUIRE(port != 0);
    json arr = json::array({ json{ { "type", "opcua_server" }, { "port", port }, { "security", "none" } } });
    CHECK(rt.drivers.load(&arr) == 0);
    mbedtls_net_free(&other);
    // free again: it starts
    CHECK(rt.drivers.load(&arr) == 1);
    { Client cl(port); UA_Variant v; CHECK(cl.read("x", &v) == UA_STATUSCODE_GOOD); UA_Variant_clear(&v); }
}

TEST_CASE("the 'opcua' alias creates the same driver" * doctest::test_suite("compatibility"))
{
    Runtime rt;
    rt.tag("x", TagType::Int, 1);
    json cfg = json{ { "type", "opcua" }, { "port", s_next_port++ }, { "security", "none" } };
    json arr = json::array({ cfg });
    CHECK(rt.drivers.load(&arr) == 1);
}

namespace {
std::mutex g_sec_mu;
std::vector<std::string> g_sec_log;
void sec_capture(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_sec_mu); g_sec_log.push_back(m); }
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(g_sec_mu); g_sec_log.clear(); } set_log_sink(sec_capture); }
    ~LogCapture() { set_log_sink(nullptr); }
    bool has(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_sec_mu);
        for(const auto& m : g_sec_log) if(m.find(part) != std::string::npos) return true;
        return false;
    }
};
} // namespace

// ---------------------------------------------------------------- security (Sign & Encrypt, trusted clients, login)

namespace {

// The same file as the project names it: a certificate is a file inside the project folder (review 4 SEC1), which is the
// folder of the test certificates here.
std::string ua_asset(const char* name);
std::string ua_rel(const char* name)
{
    const std::string full = ua_asset(name);
    project().set_dir(full.substr(0, full.find_last_of('/')));
    return name;
}

std::string ua_asset(const char* name)
{
    const char* env = std::getenv("HML_TEST_SOURCE_DIR");
    return std::string(env && *env ? env : HML_TEST_SOURCE_DIR) + "/tests/assets/opcua/" + name;
}

UA_ByteString ua_load(const std::string& path)
{
    UA_ByteString b = UA_BYTESTRING_NULL;
    auto data = read_file(path, 1 << 20);
    REQUIRE(data);
    UA_ByteString_allocBuffer(&b, data->size());
    std::memcpy(b.data, data->data(), data->size());
    return b;
}

// the secure server of these tests: the test certificates, the test client trusted
json secure_cfg(const char* security = "sign_encrypt")
{
    return json{ { "security", security }, { "cert_file", ua_rel("server.der") }, { "key_file", ua_rel("server.key") },
                 { "application_uri", "urn:hml:test:server" }, { "client_certs", json::array({ ua_rel("client.der") }) } };
}

// A client: mode None / Sign / SignAndEncrypt (with the test client's certificate), maybe a login.
// Returns the status of the connection; reads x when connected.
UA_StatusCode connect_as(uint16_t port, UA_MessageSecurityMode mode, const char* user = nullptr, const char* pass = nullptr, bool* read_ok = nullptr,
                         const std::string& server_cert = "")
{
    UA_ClientConfig cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.logging = UA_Log_Stdout_new(UA_LOGLEVEL_FATAL);
    if(mode == UA_MESSAGESECURITYMODE_NONE) {
        UA_ClientConfig_setDefault(&cfg);
        cfg.securityMode = UA_MESSAGESECURITYMODE_NONE;
        cfg.securityPolicyUri = UA_STRING_ALLOC("http://opcfoundation.org/UA/SecurityPolicy#None");
    }
    else {
        UA_ByteString cert = ua_load(ua_asset("client.der")), key = ua_load(ua_asset("client.key")), server = ua_load(server_cert.empty() ? ua_asset("server.der") : server_cert);
        UA_ClientConfig_setDefaultEncryption(&cfg, cert, key, &server, 1, nullptr, 0);
        UA_ByteString_clear(&cert); UA_ByteString_clear(&key); UA_ByteString_clear(&server);
        cfg.securityMode = mode;
        UA_String_clear(&cfg.clientDescription.applicationUri);
        cfg.clientDescription.applicationUri = UA_STRING_ALLOC("urn:hml:test:client");
    }
    if(user) UA_ClientConfig_setAuthenticationUsername(&cfg, user, pass);
    cfg.timeout = 3000;
    UA_Client* c = UA_Client_newWithConfig(&cfg);
    const std::string url = "opc.tcp://localhost:" + std::to_string(port);
    UA_StatusCode rc = UA_Client_connect(c, url.c_str());
    if(rc == UA_STATUSCODE_GOOD && read_ok) {
        UA_UInt16 ns = 0;
        UA_String uri = UA_STRING_STATIC("urn:hml:runtime");
        UA_Variant v;
        UA_Variant_init(&v);
        *read_ok = UA_Client_NamespaceGetIndex(c, &uri, &ns) == UA_STATUSCODE_GOOD
                && UA_Client_readValueAttribute(c, UA_NODEID_STRING(ns, const_cast<char*>("x")), &v) == UA_STATUSCODE_GOOD;
        UA_Variant_clear(&v);
    }
    UA_Client_disconnect(c);
    UA_Client_delete(c);
    return rc;
}

} // namespace

TEST_SUITE("security") {
// (review 4, SEC6: with "security": "none" anybody on the network could set a coil of the PLC through the HMI)
TEST_CASE("opcua server: without security clients read, and write only when the project says allow_insecure_write")
{
    LogCapture log;
    Runtime rt;
    Tag* x = rt.tag("x", TagType::Int, 5);
    Tag* run = rt.tag("run", TagType::Bool, 0);
    for(const bool listed : { false, true }) {
        json cfg{ { "security", "none" } };                         // (said here: start_opcua adds nothing)
        if(listed) cfg["tags"] = json::array({ "x", json{ { "tag", "run" }, { "access", "rw" } } });
        const uint16_t port = start_opcua(rt, cfg);
        REQUIRE(port != 0);
        {
            Client cl(port);
            UA_Variant v;
            CHECK(cl.read("x", &v) == UA_STATUSCODE_GOOD);
            CHECK(scalar_is<UA_Int64>(v, &UA_TYPES[UA_TYPES_INT64], 5));
            UA_Variant_clear(&v);
            CHECK(cl.write<UA_Int64>("x", 9, &UA_TYPES[UA_TYPES_INT64]) != UA_STATUSCODE_GOOD);
            CHECK(cl.write<UA_Boolean>("run", true, &UA_TYPES[UA_TYPES_BOOLEAN]) != UA_STATUSCODE_GOOD);
            UA_Byte level = 0xFF;
            CHECK(UA_Client_readAccessLevelAttribute(cl.c, cl.node("run"), &level) == UA_STATUSCODE_GOOD);
            CHECK((level & UA_ACCESSLEVELMASK_WRITE) == 0);         // and the node says so
        }
        CHECK(x->get_number() == 5);
        CHECK(run->get_number() == 0);
        CHECK(log.has("writing is refused"));
        rt.drivers.stop_all();
    }
    // asked for: as before, with the warning that names it
    const uint16_t port = start_opcua(rt, json{ { "security", "none" }, { "allow_insecure_write", true } });
    REQUIRE(port != 0);
    Client cl(port);
    CHECK(cl.write<UA_Boolean>("run", true, &UA_TYPES[UA_TYPES_BOOLEAN]) == UA_STATUSCODE_GOOD);
    CHECK(run->get_number() == 1);
    CHECK(log.has("\"allow_insecure_write\": values can be read and changed by anybody"));
}

TEST_CASE("opcua server: Sign & Encrypt by default; None only finds the endpoints; signed-only refused")
{
    Runtime rt;
    rt.tag("x", TagType::Int, 7);
    json cfg = secure_cfg();
    cfg.erase("security");                                       // (the default)
    const uint16_t port = start_opcua(rt, cfg);
    REQUIRE(port != 0);
    bool read = false;
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGNANDENCRYPT, nullptr, nullptr, &read) == UA_STATUSCODE_GOOD);
    CHECK(read);
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_NONE) != UA_STATUSCODE_GOOD);
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGN) != UA_STATUSCODE_GOOD);
}

TEST_CASE("opcua server: \"sign\" takes signed-only clients too")
{
    Runtime rt;
    rt.tag("x", TagType::Int, 7);
    const uint16_t port = start_opcua(rt, secure_cfg("sign"));
    REQUIRE(port != 0);
    bool read = false;
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGN, nullptr, nullptr, &read) == UA_STATUSCODE_GOOD);
    CHECK(read);
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_NONE) != UA_STATUSCODE_GOOD);
}

TEST_CASE("opcua server: a client that is not trusted is refused; with nobody trusted, everybody is")
{
    Runtime rt;
    rt.tag("x", TagType::Int, 7);
    json other = secure_cfg();
    other["client_certs"] = json::array({ ua_rel("other_server.der") });   // somebody else
    uint16_t port = start_opcua(rt, other);
    REQUIRE(port != 0);
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGNANDENCRYPT) != UA_STATUSCODE_GOOD);
    rt.drivers.stop_all();

    json nobody = secure_cfg();
    nobody.erase("client_certs");
    port = start_opcua(rt, nobody);
    REQUIRE(port != 0);
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGNANDENCRYPT) != UA_STATUSCODE_GOOD);
}

TEST_CASE("opcua server: a login instead of anonymous; the password is not logged; none without a password")
{
    LogCapture log;
    Runtime rt;
    rt.tag("x", TagType::Int, 7);
    json cfg = secure_cfg();
    cfg["username"] = "op";
    cfg["password"] = "pw-secret-123";                           // (from project.local.json on a device)
    const uint16_t port = start_opcua(rt, cfg);
    REQUIRE(port != 0);
    bool read = false;
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGNANDENCRYPT, "op", "pw-secret-123", &read) == UA_STATUSCODE_GOOD);
    CHECK(read);
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGNANDENCRYPT, "op", "wrong") != UA_STATUSCODE_GOOD);
    CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGNANDENCRYPT) != UA_STATUSCODE_GOOD);       // anonymous
    CHECK_FALSE(log.has("pw-secret-123"));
    rt.drivers.stop_all();

    json nopass = secure_cfg();
    nopass["username"] = "op";
    nopass["type"] = "opcua_server";
    nopass["port"] = s_next_port++;
    json arr = json::array({ nopass });
    CHECK(rt.drivers.load(&arr) == 0);
    CHECK(log.has("has no password yet"));
}
}

TEST_SUITE("security") {
TEST_CASE("opcua server: without cert_file the device makes its certificate once, in pki/own; a client that trusts it gets in")
{
    Runtime rt;
    namespace fs = std::filesystem;
    const hmltest::TempDir tmp("hml_opcua_server");
    const fs::path dir = tmp.path();
    const uint16_t port = s_next_port++;
    json pj = { { "tags", json::array({ json{ { "name", "x" }, { "type", "int" }, { "init", 7 } } }) },
                { "key_management", json{ { "enabled", false } } },
                { "drivers", json::array({ json{ { "type", "opcua_server" }, { "port", port }, { "client_certs", json::array({ "client.der" }) } } }) } };
    fs::copy_file(fs::u8path(ua_asset("client.der")), dir / "client.der");      // (a file of the project)
    { std::ofstream f(dir / "project.json"); f << pj.dump(); }
    static const bool registered = [] { drivers().register_builtins(); return true; }();
    (void)registered;
    std::optional<std::string> first;
    for(int run = 0; run < 2; run++) {
        Project& p = project();                                  // (the driver finds pki/ through project())
        REQUIRE(p.load((dir / "project.json").generic_string()));
        REQUIRE(p.start_drivers() == 1);
        const std::string cert = (dir / "pki" / "own" / "opcua_server.der").generic_string();
        REQUIRE(fs::exists(cert));
        CHECK(fs::exists(dir / "pki" / "own" / "opcua_server.key"));
        bool read = false;
        CHECK(connect_as(port, UA_MESSAGESECURITYMODE_SIGNANDENCRYPT, nullptr, nullptr, &read, cert) == UA_STATUSCODE_GOOD);
        CHECK(read);
        if(run == 0) first = read_file(cert, 1 << 20);
        else CHECK(read_file(cert, 1 << 20) == first);           // the same one again
        drivers().stop_all();
        p.unload();
    }
}
}

namespace {
// A PLC driver without a PLC (as in test_write_pipeline.cpp): the rows it writes, its connection, what it would send.
class UaPlc final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    std::optional<WriteProblem> write_route(const Tag& t, const Value&, std::string*) const override
    {
        { std::lock_guard<std::mutex> l(asked_lock); asked_on.push_back(std::this_thread::get_id()); }    // (write_tag asks: on the thread that writes)
        auto it = route.find(&t);
        return it == route.end() ? std::nullopt : it->second;
    }
    mutable std::mutex asked_lock;
    mutable std::vector<std::thread::id> asked_on;
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) queue.push_back(v); }, true);
    }
    void up(Runtime& rt) { link_set(true); link_polled(); for(int i = 0; i < 3; i++) rt.pump(); }
    void connected_not_read() { link_set(true); }
    void down() { link_set(false); }
    std::map<const Tag*, std::optional<WriteProblem>> route;
    std::vector<Value> queue;
};
} // namespace

// A client's write goes through the one write pipeline (write_tag.hpp): every reason it is not written is a Bad status
// that says which (it was Good when the tag's PLC was away or did not write the row, or when the guard refused it) -
// and the tag keeps its value, nothing goes to the PLC, nothing in the operation log, no "Not sent" sign.
TEST_CASE("opcua server: every reason a client's write is not written -> its status code; the tag as it was" * doctest::test_suite("safety"))
{
    enum class Why { Allowed, NodeRo, Type, Range, Long, Runtime, Guarded, RowRo, WriteRanges, Away, NotRead };
    struct Case { Why why; const char* name; UA_StatusCode want; };
    const Case cases[] = {
        { Why::Allowed, "allowed", UA_STATUSCODE_GOOD },
        { Why::NodeRo, "a node \"access\": \"ro\"", UA_STATUSCODE_BADNOTWRITABLE },
        { Why::Type, "another type than the node's", UA_STATUSCODE_BADTYPEMISMATCH },
        { Why::Range, "outside min / max", UA_STATUSCODE_BADOUTOFRANGE },
        { Why::Long, "a text longer than 256 bytes", UA_STATUSCODE_BADOUTOFRANGE },
        { Why::Runtime, "a tag the runtime reports", UA_STATUSCODE_BADNOTWRITABLE },
        { Why::Guarded, "a field of a system page", UA_STATUSCODE_BADNOTWRITABLE },
        { Why::RowRo, "a row its PLC does not write", UA_STATUSCODE_BADNOTWRITABLE },
        { Why::WriteRanges, "outside write_ranges", UA_STATUSCODE_BADNOTWRITABLE },
        { Why::Away, "its PLC away", UA_STATUSCODE_BADNOCOMMUNICATION },
        { Why::NotRead, "its PLC connected, not read yet", UA_STATUSCODE_BADWAITINGFORINITIALDATA },
    };
    namespace fs = std::filesystem;
    const hmltest::TempDir tmp("hml_opcua_pipeline");
    const fs::path dir = tmp.path();
    for(const Case& c : cases) {
        const std::string what = c.name;
        CAPTURE(what);
        Runtime rt;
        struct Done {
            ~Done() { write_notices_clear(); operation_log().clear(); drivers().stop_all(); }
        } done;
        const bool text = c.why == Why::Long;
        const std::string name = c.why == Why::Runtime ? "sys.alarm.pipe" : "pipe";
        const Value init = text ? Value::string("a") : Value::number(10, TagType::Int);
        Tag* t = tags().create(name, text ? TagType::String : TagType::Int, &init, !text, 0, 100);
        REQUIRE(t);
        if(c.why == Why::Guarded) t->set_guarded(true);
        auto p = std::make_unique<UaPlc>();
        UaPlc* plc = p.get();
        plc->set_name("plc");
        plc->down();
        drivers().add(std::move(p));
        plc->map(t);
        if(c.why == Why::RowRo) plc->route[t] = WriteProblem::NotWritable;
        if(c.why == Why::WriteRanges) plc->route[t] = WriteProblem::NotAllowed;
        if(c.why == Why::NotRead) plc->connected_not_read();
        else if(c.why != Why::Away) plc->up(rt);
        json oplog_cfg = json::object();
        REQUIRE(operation_log().load(&oplog_cfg, dir.string()));
        const size_t lines_before = operation_log().query().size();
        json node = { { "tag", name }, { "access", c.why == Why::NodeRo ? "ro" : "rw" } };
        uint16_t port = start_opcua(rt, json{ { "tags", json::array({ node }) } });
        REQUIRE(port != 0);
        Client cl(port);
        plc->queue.clear();
        write_notices_clear();
        const std::string before = t->get().format();

        UA_StatusCode rc;
        if(text) rc = cl.write_string(name.c_str(), std::string(300, 'x').c_str());
        else if(c.why == Why::Type) rc = cl.write<UA_Int32>(name.c_str(), 7, &UA_TYPES[UA_TYPES_INT32]);
        else rc = cl.write<UA_Int64>(name.c_str(), c.why == Why::Range ? 500 : 7, &UA_TYPES[UA_TYPES_INT64]);
        rt.pump();
        CHECK_MESSAGE(rc == c.want, UA_StatusCode_name(rc));
        CHECK(operation_log().query().size() == lines_before);           // (outside access: not a person's operation)
        CHECK(write_notices(millis(), 60000).empty());                    // (the person at the panel did nothing)
        if(c.why == Why::Allowed) {
            CHECK(t->get().format() == before);                       // (it goes to the PLC: the tag at the next read - #483)
            CHECK(plc->queue.size() == 1);
            continue;
        }
        CHECK(t->get().format() == before);
        CHECK(plc->queue.empty());
    }
}

// A client's write is queued by the server's thread and written by the UI thread (network_writes.hpp, issue #483): the
// server answers with what the pipeline said there - here, the test's thread is the UI thread.
namespace {
struct UaCase {
    Runtime& rt;
    Tag* t = nullptr;
    UaPlc* plc = nullptr;
    uint16_t port = 0;
    explicit UaCase(Runtime& r) : rt(r)
    {
        const Value init = Value::number(10, TagType::Int);
        t = tags().create("pipe", TagType::Int, &init, true, 0, 100);
        REQUIRE(t);
        auto p = std::make_unique<UaPlc>();
        plc = p.get();
        plc->set_name("plc");
        drivers().add(std::move(p));
        plc->map(t);
        plc->up(rt);
        port = start_opcua(rt, json{ { "tags", json::array({ "pipe" }) } });
        REQUIRE(port != 0);
    }
    ~UaCase() { write_notices_clear(); rt.drivers.stop_all(); drivers().stop_all(); }
};
// a client's write from its own thread, without running the queue meanwhile (the UI thread held up)
struct LateWrite {
    std::atomic<bool> done{ false };
    UA_StatusCode rc = UA_STATUSCODE_GOOD;
    std::thread asker;
    LateWrite(Client& cl, const char* name, UA_Int64 value)
    {
        asker = std::thread([this, &cl, name, value] {
            UA_Variant v;
            UA_Variant_init(&v);
            UA_Int64 x = value;
            UA_Variant_setScalar(&v, &x, &UA_TYPES[UA_TYPES_INT64]);
            rc = UA_Client_writeValueAttribute(cl.c, cl.node(name), &v);
            done = true;
        });
    }
    ~LateWrite() { if(asker.joinable()) asker.join(); }
};
} // namespace

TEST_CASE("opcua server: a client's write is written by the UI thread and answered with the pipeline's result" * doctest::test_suite("safety"))
{
    Runtime rt;
    UaCase c(rt);
    Client cl(c.port);
    c.plc->asked_on.clear();
    CHECK(cl.write<UA_Int64>("pipe", 7, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_GOOD);
    rt.pump();
    CHECK(c.t->get_number() == 10);                                  // (it went to the PLC: the tag at the next read - #483)
    CHECK(c.plc->queue.size() == 1);
    c.plc->down();                                                   // (the pipeline refuses: its PLC is away)
    CHECK(cl.write<UA_Int64>("pipe", 8, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_BADNOCOMMUNICATION);
    CHECK(c.t->get_number() == 10);
    CHECK(c.plc->queue.size() == 1);
    std::lock_guard<std::mutex> l(c.plc->asked_lock);
    REQUIRE(c.plc->asked_on.size() == 2);
    for(const std::thread::id id : c.plc->asked_on) CHECK(id == std::this_thread::get_id());   // (not the server's thread)
}

TEST_CASE("opcua server: one Write request of 300 values is written in a few passes of the loop, not one pass per value (#483)" * doctest::test_suite("performance efficiency"))
{
    Runtime rt;
    UaCase c(rt);
    Client cl(c.port);
    constexpr size_t kN = 300;
    std::vector<UA_Int64> vals(kN);
    std::vector<UA_WriteValue> wv(kN);
    for(size_t i = 0; i < kN; i++) {
        vals[i] = static_cast<UA_Int64>(i % 100 + 1);
        UA_WriteValue_init(&wv[i]);
        wv[i].nodeId = cl.node("pipe");
        wv[i].attributeId = UA_ATTRIBUTEID_VALUE;
        wv[i].value.hasValue = true;
        UA_Variant_setScalar(&wv[i].value.value, &vals[i], &UA_TYPES[UA_TYPES_INT64]);
    }
    std::atomic<bool> done{ false };
    std::vector<UA_StatusCode> results;
    UA_StatusCode service = UA_STATUSCODE_BADINTERNALERROR;
    std::thread asker([&] {
        UA_WriteRequest req;
        UA_WriteRequest_init(&req);
        req.nodesToWrite = wv.data();
        req.nodesToWriteSize = kN;
        UA_WriteResponse resp = UA_Client_Service_write(cl.c, req);
        service = resp.responseHeader.serviceResult;
        results.assign(resp.results, resp.results + resp.resultsSize);
        UA_WriteResponse_clear(&resp);
        done = true;
    });
    // the main loop: a pass, then the rest of a frame
    int passes = 0;
    while(!done && passes < 2000) { if(network_writes().run() > 0) passes++; sleep_ms(5); }
    asker.join();
    rt.pump();
    CHECK_MESSAGE(service == UA_STATUSCODE_GOOD, UA_StatusCode_name(service));
    REQUIRE(results.size() == kN);
    for(UA_StatusCode rc : results) CHECK_MESSAGE(rc == UA_STATUSCODE_GOOD, UA_StatusCode_name(rc));
    CHECK(passes <= 30);                                             // (it was 300: one value a pass)
    MESSAGE("passes for " << kN << " values: " << passes);
    REQUIRE_FALSE(c.plc->queue.empty());
    CHECK(c.plc->queue.back().num == static_cast<double>(vals.back()));   // (the last value of the request wins)
}

TEST_CASE("opcua server: the UI thread held up over 1 s - the client gets BadTimeout and the write is never done" * doctest::test_suite("safety"))
{
    Runtime rt;
    UaCase c(rt);
    Client cl(c.port);
    const uint32_t t0 = millis();
    {
        LateWrite w(cl, "pipe", 42);
        sleep_ms(1300);                                              // (this thread - the UI thread - does not run the queue)
        while(!w.done) sleep_ms(5);
        CHECK(millis() - t0 < 3000);
        CHECK_MESSAGE(w.rc == UA_STATUSCODE_BADTIMEOUT, UA_StatusCode_name(w.rc));
    }
    for(int i = 0; i < 5; i++) rt.pump();                            // (the UI thread runs again: nothing left to write)
    CHECK(network_writes().waiting() == 0);
    CHECK(c.t->get_number() == 10);
    CHECK(c.plc->queue.empty());
    // ... and the next write, taken in time, is written
    CHECK(cl.write<UA_Int64>("pipe", 43, &UA_TYPES[UA_TYPES_INT64]) == UA_STATUSCODE_GOOD);
    rt.pump();
    REQUIRE(c.plc->queue.size() == 1);                               // (to the PLC: the tag at the next read - #483)
}

TEST_CASE("opcua server: a write that waits while the drivers stop - answered at once, never done, no deadlock" * doctest::test_suite("safety"))
{
    Runtime rt;
    UaCase c(rt);
    {
        Client cl(c.port);
        LateWrite w(cl, "pipe", 42);
        for(int i = 0; i < 2000 && !w.done && network_writes().waiting() == 0; i++) sleep_ms(1);   // (the server's callback waits for this thread)
        CHECK(network_writes().waiting() == 1);
        const uint32_t t0 = millis();
        rt.drivers.stop_all();                                       // (a reload, Driver Apply, the exit: stops the server too)
        CHECK(millis() - t0 < 900);                                  // (the waiting callback gave up: the server's thread was joined)
        while(!w.done) sleep_ms(5);
        CHECK_MESSAGE(w.rc == UA_STATUSCODE_BADTIMEOUT, UA_StatusCode_name(w.rc));   // (answered before its server stopped)
    }
    for(int i = 0; i < 5; i++) rt.pump();
    CHECK(network_writes().waiting() == 0);
    CHECK(c.t->get_number() == 10);
    CHECK(c.plc->queue.empty());
}

#else

using namespace hml;
using hmltest::Runtime;

TEST_CASE("opcua: driver is unavailable in this build")
{
    Runtime rt;
    json arr = json::array({ json{ { "type", "opcua_server" } } });
    CHECK(rt.drivers.load(&arr) == 0);
}

#endif
