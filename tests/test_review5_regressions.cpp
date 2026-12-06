// Review 5 (issue #434), second pass: what the fixes of the review themselves broke for a project that ran before -
// an update must not change what a running project reads, writes and talks to (Q2: the driver's own "swap_words";
// Q3: the numbers among a driver's settings), and a number a tag cannot hold exactly is said (Q10).
#include <doctest.h>
#include "check.hpp"
#include "check_internal.hpp"
#include "driver.hpp"
#include "jsonutil.hpp"
#include "lvgl_fixture.hpp"
#include "tag.hpp"
#include "util.hpp"

#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_review5r_test_" + std::to_string(n++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempDir() { std::error_code ec; fs::remove_all(dir, ec); }
    // what `hml_runtime --check` says of a project with these drivers: the problems, then the advice ("advice: ...")
    std::string check(const std::string& drivers)
    {
        std::ofstream(dir / "project.json", std::ios::binary)
            << R"({ "start_screen": "m", "tags": [ { "name": "a", "type": "int" } ], "screens": [ { "name": "m", "children": [] } ], "drivers": [ )" << drivers << " ] }";
        std::vector<CheckProblem> advice;
        std::string all = "\n";
        for(const CheckProblem& p : check_project((dir / "project.json").generic_string(), nullptr, nullptr, &advice)) all += p.line() + "\n";
        for(const CheckProblem& p : advice) all += "advice: " + p.line() + "\n";
        return all;
    }
};

bool in(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::mutex g_mu;
std::vector<std::string> g_log;
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(g_mu); g_log.clear(); } set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_mu); g_log.push_back(m); }); }
    ~LogCapture() { set_log_sink(nullptr); }
    int count(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_mu);
        int n = 0;
        for(const std::string& m : g_log) if(m.find(part) != std::string::npos) n++;
        return n;
    }
};

} // namespace

// ================================================================ Q2: the driver's own "swap_words"

TEST_CASE("check: a driver's own \"swap_words\" is advice - not used, and never was - and no problem: such a project is installed as before (review 5, Q2)")
{
    TempDir d;
    for(const char* type : { "modbus_tcp", "modbus_rtu", "modbus_ascii", "slmp", "fins" }) {
        CAPTURE(type);
        const std::string head = std::string(R"({ "type": ")") + type + R"(", "name": "plc", "host": "h", )";
        const std::string old = d.check(head + R"("swap_words": true, "map": [] })");
        CHECK_MESSAGE(in(old, "advice: project.json: drivers[0] (plc): \"swap_words\" among the settings of the driver is not used, and never was"), old);
        CHECK_MESSAGE(in(old, "\"default_swap_words\": true"), old);                   // ... and the key that does it
        CHECK_MESSAGE(!in(old, "\nproject.json: drivers[0]"), old);                      // no problem
        // false: no wish, nothing to say; the new key: known
        for(const char* quiet : { R"("swap_words": false, "map": [] })", R"("default_swap_words": true, "map": [] })", R"("default_swap_words": false, "map": [] })" }) {
            const std::string c = d.check(head + quiet);
            CHECK_MESSAGE(!in(c, "swap_words"), c);
        }
        // (the runtime: the key is not the default of the rows - the drivers' own tests read and write through it)
        LogCapture log;
        CHECK_FALSE(driver_default_swap_words(json::parse(R"({ "swap_words": true })"), type));
        CHECK(log.count(std::string(type) + ": \"swap_words\" among the settings of the driver is not used, and never was") == 1);
        CHECK(driver_default_swap_words(json::parse(R"({ "default_swap_words": true })"), type));
        CHECK_FALSE(driver_default_swap_words(json::parse(R"({ "swap_words": false })"), type));
        CHECK(log.count("never was") == 1);
    }
    // a driver without 16-bit words has no such setting at all: an unknown key, as ever
    const std::string s7 = d.check(R"({ "type": "s7", "name": "cpu", "host": "h", "swap_words": true, "map": [] })");
    CHECK_MESSAGE(in(s7, "\nproject.json: drivers[0] (cpu): unknown key \"swap_words\""), s7);
    CHECK_MESSAGE(!in(s7, "never was"), s7);
}

// ================================================================ Q3: the numbers among a driver's settings

TEST_CASE("drivers: every number a driver of 0.9.1 used is used as it was - nothing that ran is clamped to another value (review 5, Q3)")
{
    // (type, key, default, written, what the driver of v0.9.1 used: its own cast / std::max / std::clamp of that release)
    struct Row { const char* type; const char* key; double dflt; double written; double used; };
    const Row rows[] = {
        // poll_ms: std::max(10.0, x), cut to a whole number - no upper limit
        { "modbus_tcp", "poll_ms", 200, 5, 10 }, { "modbus_tcp", "poll_ms", 200, 10, 10 }, { "modbus_rtu", "poll_ms", 200, 250.9, 250 },
        { "modbus_tcp", "poll_ms", 200, 7200000, 7200000 }, { "slmp", "poll_ms", 200, 1, 10 }, { "slmp", "poll_ms", 200, 86400000, 86400000 },
        { "fins", "poll_ms", 200, 9.99, 10 }, { "s7", "poll_ms", 200, 3600001, 3600001 }, { "enip", "poll_ms", 200, 20.5, 20 }, { "ethernet_ip", "poll_ms", 200, -3, 10 },
        // timeout_ms: Modbus took the number as written; the others std::clamp(x, 50, 60000) (MQTT from 200, OPC UA from 500)
        { "modbus_tcp", "timeout_ms", 1000, 5, 5 }, { "modbus_tcp", "timeout_ms", 1000, 120000, 120000 }, { "modbus_ascii", "timeout_ms", 500, 1000.7, 1000 },
        { "slmp", "timeout_ms", 1000, 10, 50 }, { "slmp", "timeout_ms", 1000, 70000, 60000 }, { "fins", "timeout_ms", 1000, 49, 50 }, { "s7", "timeout_ms", 1000, 60001, 60000 },
        { "enip", "timeout_ms", 1000, 50, 50 }, { "mqtt", "timeout_ms", 5000, 100, 200 }, { "mqtt", "timeout_ms", 5000, 70000, 60000 },
        { "opcua_client", "timeout_ms", 5000, 100, 500 }, { "opcua_client", "timeout_ms", 5000, 60000, 60000 },
        { "mqtt", "reconnect_ms", 1000, 5, 100 }, { "mqtt", "reconnect_ms", 1000, 40000, 30000 }, { "opcua_client", "reconnect_ms", 1000, 99, 100 },
        { "mqtt", "keepalive_s", 30, 1, 5 }, { "mqtt", "keepalive_s", 30, 4000, 3600 }, { "mqtt", "keepalive_s", 30, 30.7, 30 }, { "mqtt", "keepalive_s", 30, 2.5, 5 },
        { "opcua_client", "publish_ms", 500, 10, 50 }, { "opcua_client", "publish_ms", 500, 70000, 60000 }, { "opcua_client", "publish_ms", 500, 250.5, 250 },
        // addresses inside their range: as written
        { "modbus_tcp", "unit_id", 1, 255, 255 }, { "modbus_tcp", "unit_id", 1, 248, 248 }, { "modbus_tcp", "unit_id", 1, 0, 0 }, { "modbus_rtu", "unit_id", 1, 247, 247 },
        { "modbus_tcp", "port", 502, 65535, 65535 }, { "mqtt", "port", 8883, 1, 1 }, { "opcua_server", "port", 4840, 48400, 48400 },
    };
    LogCapture log;
    for(const Row& r : rows) {
        CAPTURE(r.type);
        CAPTURE(r.key);
        CAPTURE(r.written);
        const json cfg{ { r.key, r.written == std::floor(r.written) ? json(static_cast<long long>(r.written)) : json(r.written) } };
        const int said = log.count(" is used (a setting outside its range)");
        CHECK(driver_number(cfg, r.type, r.key, r.dflt) == r.used);
        // ... and a value that is not used as written is never brought to another one silently
        CHECK(log.count(" is used (a setting outside its range)") == said + (r.used != r.written ? 1 : 0));
        CHECK(driver_address_problem(cfg, r.type).empty());
    }
}

TEST_CASE("drivers: an address outside its range names no device - every such setting of every driver stops the driver, none is made to fit (review 5, Q3)" * doctest::test_suite("safety"))
{
    struct Row { const char* type; const char* key; double bad; const char* range; };
    const Row rows[] = {
        { "modbus_tcp", "port", 0, "1 .. 65535" }, { "modbus_tcp", "port", 65536, "1 .. 65535" }, { "modbus_tcp", "unit_id", 256, "0 .. 255" }, { "modbus_tcp", "unit_id", -1, "0 .. 255" },
        { "modbus_rtu", "unit_id", 248, "0 .. 247" }, { "modbus_ascii", "unit_id", 255, "0 .. 247" },
        { "slmp", "port", 70000, "1 .. 65535" }, { "slmp", "network", 256, "0 .. 255" }, { "slmp", "pc", 300, "0 .. 255" }, { "slmp", "io", 65536, "0 .. 65535" }, { "slmp", "station", 256, "0 .. 255" },
        { "fins", "port", -1, "1 .. 65535" }, { "fins", "dest_network", 256, "0 .. 255" }, { "fins", "dest_node", 256, "0 .. 255" }, { "fins", "dest_unit", 256, "0 .. 255" }, { "fins", "node", 255, "0 .. 254" },
        { "s7", "port", 99999, "1 .. 65535" }, { "s7", "rack", 8, "0 .. 7" }, { "s7", "slot", 32, "0 .. 31" }, { "s7", "slot", 1.5, "0 .. 31" },
        { "enip", "port", 0, "1 .. 65535" }, { "enip", "slot", 256, "0 .. 255" }, { "ethernet_ip", "slot", -1, "0 .. 255" },
        { "mqtt", "port", 65536, "1 .. 65535" }, { "opcua_server", "port", 0, "1 .. 65535" }, { "opcua", "port", 70000, "1 .. 65535" },
    };
    TempDir d;
    for(const Row& r : rows) {
        CAPTURE(r.type);
        CAPTURE(r.key);
        CAPTURE(r.bad);
        const DriverNumberRange* range = driver_number_range(r.type, r.key);
        REQUIRE(range);
        CHECK(range->address);
        CHECK(range->text() == r.range);
        const json bad = r.bad == std::floor(r.bad) ? json(static_cast<long long>(r.bad)) : json(r.bad);
        const json cfg{ { r.key, bad } };
        const std::string why = driver_address_problem(cfg, r.type);
        CHECK_MESSAGE(in(why, std::string(r.key) + " " + number_text(r.bad) + " is not a whole number " + r.range), why);
        // `--check`: a problem (the project is not installed), with what happens
        const std::string c = d.check(json{ { "type", r.type }, { "name", "dev" }, { "host", "h" }, { "tls", true }, { r.key, bad } }.dump());
        CHECK_MESSAGE(in(c, std::string("\nproject.json: drivers[0] (dev): ") + r.key + " " + number_text(r.bad) + ": " + r.range + " (a whole number) - the driver is not started"), c);
    }
    // what is no address is never a reason not to start
    for(const char* key : { "poll_ms", "timeout_ms", "reconnect_ms", "publish_ms", "keepalive_s", "qos", "baud", "data_bits", "stop_bits" })
        for(const char* type : { "modbus_rtu", "slmp", "mqtt", "opcua_client" }) {
            const DriverNumberRange* range = driver_number_range(type, key);
            if(range) CHECK_FALSE(range->address);
            CHECK(driver_address_problem(json{ { key, -5 } }, type).empty());
        }
}

TEST_CASE("check: a time or a count outside its range is advice with what is used - a project that ran with it is still installed; 0 for poll_ms stays a problem (review 5, Q3)")
{
    TempDir d;
    const std::string c = d.check(R"({ "type": "modbus_tcp", "name": "plc", "host": "h", "unit_id": 255, "poll_ms": 5, "timeout_ms": 120000, "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "a", "addr": 0, "unit_id": 255 } ] },
        { "type": "mqtt", "name": "broker", "host": "b", "qos": 2, "keepalive_s": 1, "timeout_ms": 250.5 },
        { "type": "modbus_rtu", "name": "line", "device": "COM9", "stop_bits": 3, "poll_ms": 0, "timeout_ms": "x", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "a", "addr": 1, "unit_id": 250 } ] })");
    for(const char* want : { "advice: project.json: drivers[0] (plc): poll_ms 5: 10 .. 4294967295 (a whole number) - 10 is used",
                             "advice: project.json: drivers[1] (broker): qos 2: 0 .. 1 (a whole number)",
                             "advice: project.json: drivers[1] (broker): keepalive_s 1: 5 .. 3600 (a whole number) - 5 is used",
                             "advice: project.json: drivers[1] (broker): timeout_ms 250.5: 200 .. 60000 (a whole number) - 250 is used",
                             "advice: project.json: drivers[2] (line): stop_bits 3: 1 .. 2 (a whole number)",
                             "\nproject.json: drivers[2] (line): poll_ms: more than 0 ms", "\nproject.json: drivers[2] (line): timeout_ms: more than 0 ms",
                             "\nproject.json: drivers[2] (line): map[0]: unit_id 250: 0 .. 247 (a whole number) - the driver is not started" }) {
        CAPTURE(want);
        CHECK_MESSAGE(in(c, want), c);
    }
    // unit 255 and a long timeout of Modbus TCP: nothing to say (0.9.1 ran with both)
    CHECK_MESSAGE(!in(c, "unit_id 255"), c);
    CHECK_MESSAGE(!in(c, "timeout_ms 120000"), c);
    CHECK_MESSAGE(!in(c, "\nproject.json: drivers[0]"), c);
    CHECK_MESSAGE(!in(c, "\nproject.json: drivers[1] (broker): qos"), c);
}

// ================================================================ Q10: a whole number a tag cannot hold as it is written

TEST_CASE("Tag::from_text: a whole number beyond 2^53 that cannot be held as it is written is refused with the reason (review 5, Q10)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Tag* big = rt.tag("big", TagType::Int, 0);
    std::string why;
    ValueFit fit = ValueFit::Ok;
    // (--set big=9007199254740993 wrote 9007199254740992 and said nothing)
    CHECK_FALSE(big->from_text("9007199254740993", &fit, &why));
    CHECK(fit == ValueFit::OutOfRange);
    CHECK(why == "9007199254740993 cannot be held as it is written: whole numbers are exact up to 9007199254740992 (2^53), the nearest one beyond is 9007199254740992");
    CHECK_FALSE(big->from_text(" -9007199254740993 ", &fit, &why));
    CHECK(why.find("-9007199254740993 cannot be held as it is written") == 0);
    CHECK(why.find("the nearest one beyond is -9007199254740992") != std::string::npos);
    CHECK_FALSE(big->from_text("18014398509481985", &fit, &why));
    // what a double holds exactly is taken as ever
    for(const char* fine : { "9007199254740992", "-9007199254740992", "9007199254740991", "9007199254740994", "18014398509481984", "+0009007199254740992", "1152921504606846976", "0", "42" }) {
        CAPTURE(fine);
        const auto v = big->from_text(fine, &fit, &why);
        REQUIRE(v);
        CHECK(fit == ValueFit::Ok);
        CHECK(why.empty());
    }
    CHECK(big->from_text("9007199254740992")->num == 9007199254740992.0);
}
