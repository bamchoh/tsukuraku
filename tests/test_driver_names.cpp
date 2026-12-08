// The names of the drivers (driver_names: a driver's name is its ID - its "name", else its type; #483) and a driver of the
// project that does not run (its settings cannot be used, it did not start): what the screen, the writes and the alarms
// make of them. Review 6, Q2-3.
#include <doctest.h>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
#include "alarm.hpp"
#include "data_transfer.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "system_settings.hpp"
#include "users.hpp"
#include "write_tag.hpp"
#include "temp_dir.hpp"

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {
struct TempDir {
    hmltest::TempDir tmp{ "hml_driver_names_test" };
    fs::path dir = tmp.path();
    ~TempDir()
    {
        project().stop_logs();
        users().clear();
    }
    std::string base() const { return dir.generic_string(); }
};
double tagnum(const char* name) { Tag* t = tags().find(name); return t ? t->get_number() : -999; }

// Each test leaves the global registry, the tags' drivers and the alarms as it found them.
struct Cleanup {
    ~Cleanup()
    {
        drivers().stop_all();
        mark_device_drivers(nullptr);
        alarms().clear();
        comm_watch_configure(nullptr);
    }
};
} // namespace

TEST_CASE("driver names: a driver's name is its ID - its \"name\", else its type; nothing is numbered (#483)" * doctest::test_suite("safety"))
{
    const json arr = json::parse(R"([
        { "type": "modbus_tcp", "map": [ { "tag": "a" } ] },
        { "type": "modbus_tcp", "name": "press", "map": [ { "tag": "b" } ] },
        { "type": "slmp", "name": "plc" },
        { "type": "fins", "name": "plc2", "enabled": false },
        { "type": "modbus_rtu" },
        { "name": 5 } ])");
    // (an old project with one driver of a type and no "name" keeps its name; "#2" is never made - two of one name are a
    // --check problem)
    CHECK(driver_names(&arr) == std::vector<std::string>{ "modbus_tcp", "press", "plc", "plc2", "modbus_rtu", "driver" });
    CHECK(driver_names(nullptr).empty());
    const json two = json::parse(R"([ { "type": "s7" }, { "type": "s7", "name": "s7#2" }, { "type": "s7" } ])");
    CHECK(driver_names(&two) == std::vector<std::string>{ "s7", "s7#2", "s7" });
    // the tags' devices and the "No connection" alarms go by these names
    bool b_found = false;
    for(const TagDevice& d : tag_devices(&arr)) if(d.tag == "b") { CHECK(d.driver == "press"); b_found = true; }
    CHECK(b_found);
    std::vector<std::string> alarm_names;
    for(const json& a : comm_alarm_items(&arr)) alarm_names.push_back(a["name"].get<std::string>());
    CHECK(alarm_names == std::vector<std::string>{ "comm.modbus_tcp", "comm.press", "comm.plc", "comm.modbus_rtu" });
}

// (two modbus_tcp drivers without a name, written to: test_driver_modbus.cpp - a device on this machine)

TEST_CASE("a driver of the project that does not run - its settings cannot be used - is a lost connection with its reason: values greyed, alarms not checked, the badge says why (review 6, Q2-3)" * doctest::test_suite("safety"))
{
    Runtime rt;
    TempDir dir;
    Cleanup cleanup;
    Tag* t = rt.tag("t", TagType::Int, 42);
    rt.tag("sp", TagType::Int, 7);
    rt.tag("ok", TagType::Bool, 1);
    // a serial line without "device" (and no "host"): the driver cannot be made
    const json arr = json::parse(R"([ { "type": "modbus_rtu", "name": "line", "unit_id": 1, "status_tag": "ok",
        "map": [ { "tag": "t", "area": "holding", "addr": 1 }, { "tag": "sp", "area": "holding", "addr": 2 } ] } ])");
    drivers().register_builtins();
    mark_device_drivers(&arr);
    const json acfg = json::parse(R"({ "items": [ { "name": "hi", "tag": "t", "condition": "gt", "value": 40, "message": "t high" } ] })");
    REQUIRE(alarms().load(&acfg, dir.base(), false, &arr) >= 1);
    CHECK(drivers().load(&arr) == 0);
    REQUIRE(drivers().all().size() == 1);                         // (it was not there at all: its tags looked good)
    Driver* d = drivers().all()[0];
    CHECK(d->name() == "line");
    CHECK(std::string(d->type()) == "modbus_rtu");
    CHECK(d->parked());
    CHECK(d->link_state() == 0);
    CHECK(driver_parked_text(d->parked_why()) == "Not started: its settings cannot be used");
    CHECK(tagnum("ok") == 0);                                     // its status tag: not read
    CHECK(tag_device_offline(*t));                                  // greyed
    comm_watch_configure(nullptr);
    comm_watch_poll(1000);
    comm_watch_poll(9000);                                        // (after the grace time)
    const std::string badge = comm_watch_text();
    MESSAGE(badge);
    CHECK(badge.find("line: Not started: its settings cannot be used") != std::string::npos);
    CHECK(tagnum("sys.comm.down") == 1);
    CHECK(tagnum("sys.comm.lost.line") == 1);                     // (its "No connection" alarm watches it)
    CHECK(tagnum("sys.alarm.unchecked") == 1);                    // "hi" on t: the device is away - not checked
    // a write: not as if the PLC had it
    const WriteResult w = write_check(*tags().find("sp"), WriteInput::exact(Value::number(8, TagType::Int)), { WriteFrom::Action });
    CHECK(w.step == WriteStep::Link);
    CHECK(tagnum("sp") == 7);
}

// Review of #486, Q5B-1: a project of 0.11.0 with two drivers of one name (two modbus_tcp without "name") runs on an
// updated device (--check finds a problem; the device runs what it has). The second ran under the first one's name: its
// tags were the first one's - never greyed when its PLC went, written to the other PLC. Now it is not started: parked
// under the name 0.11.0 gave it, its tags greyed, their writes refused, the badge says what to do.
TEST_CASE("driver names: the second driver of one name is not started - parked as '<name>#2', its own tags greyed and their writes refused; a switched-off first counts (Q5B-1)" * doctest::test_suite("safety"))
{
    Runtime rt;
    TempDir dir;
    Cleanup cleanup;
    Tag* a = rt.tag("a", TagType::Int, 1);
    Tag* b = rt.tag("b", TagType::Int, 2);
    const json arr = json::parse(R"([
        { "type": "modbus_tcp", "host": "127.0.0.1", "port": 48801, "enabled": false, "map": [ { "tag": "a", "area": "holding", "addr": 1 } ] },
        { "type": "modbus_tcp", "host": "127.0.0.1", "port": 48802, "map": [ { "tag": "b", "area": "holding", "addr": 2 } ] } ])");
    CHECK(driver_names(&arr) == std::vector<std::string>{ "modbus_tcp", "modbus_tcp" });
    CHECK(driver_run_names(&arr) == std::vector<std::string>{ "modbus_tcp", "modbus_tcp#2" });
    drivers().register_builtins();
    mark_device_drivers(&arr);
    CHECK(a->write_driver().empty());                              // (switched off: no device)
    CHECK(b->write_driver() == "modbus_tcp#2");                    // (not the first one's: a write of b never goes to PLC A)
    const json acfg = json::parse(R"({ "items": [ { "name": "hi", "tag": "b", "condition": "gt", "value": 0, "message": "b high" } ] })");
    REQUIRE(alarms().load(&acfg, dir.base(), false, &arr) >= 1);
    CHECK(drivers().load(&arr) == 0);
    REQUIRE(drivers().all().size() == 1);
    Driver* d2 = drivers().all()[0];
    CHECK(d2->name() == "modbus_tcp#2");
    CHECK(d2->parked());
    CHECK(driver_parked_text(d2->parked_why()) == "Not started: modbus_tcp - two drivers named 'modbus_tcp': open the project in the designer and save it");
    CHECK(tag_device_offline(*b));                                 // greyed
    comm_watch_configure(nullptr);
    comm_watch_poll(1000);
    comm_watch_poll(9000);
    const std::string badge = comm_watch_text();
    MESSAGE(badge);
    CHECK(badge.find("modbus_tcp#2: Not started: modbus_tcp - two drivers named 'modbus_tcp'") != std::string::npos);
    CHECK(tagnum("sys.comm.lost.modbus_tcp#2") == 1);
    CHECK(tagnum("sys.alarm.unchecked") == 1);                    // "hi" on b: its device is away - not checked
    const WriteResult w = write_check(*b, WriteInput::exact(Value::number(7, TagType::Int)), { WriteFrom::Action });
    MESSAGE(w.why);
    CHECK(w.step == WriteStep::Link);
    CHECK(w.why.find("modbus_tcp#2") != std::string::npos);
    std::vector<std::string> alarm_names;
    for(const json& x : comm_alarm_items(&arr)) alarm_names.push_back(x["name"].get<std::string>());
    CHECK(alarm_names == std::vector<std::string>{ "comm.modbus_tcp#2" });
    // the numbering of 0.11.0: every entry counts, a switched-off one too; a "x#2" written by hand is not made twice
    const json four = json::parse(R"([ { "type": "s7", "enabled": false }, { "type": "s7", "name": "s7#2" }, { "type": "s7" }, { "type": "s7" } ])");
    CHECK(driver_run_names(&four) == std::vector<std::string>{ "s7", "s7#2", "s7#3", "s7#4" });
}

// Q5B-2: the settings the device keeps (project.local.json, written by 0.11.0 with "modbus_tcp" and "modbus_tcp#2") went to
// EVERY driver of the name - both talked to PLC A. A key is one driver's: the first of the name. A key that matches no
// driver ("modbus_tcp#2" now) is said in the log, kept in the file, not used.
TEST_CASE("project.local.json: a key is applied to one driver, the first of the name; a key that matches no driver is said (Q5B-2)" * doctest::test_suite("safety"))
{
    Runtime rt;
    TempDir dir;
    Cleanup cleanup;
    {
        std::ofstream(dir.dir / "project.json") << R"json({ "start_screen": "main", "screens": [ { "name": "main", "children": [] } ],
          "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" } ],
          "drivers": [
            { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "a", "area": "holding", "addr": 1 } ] },
            { "type": "modbus_tcp", "host": "10.0.0.2", "map": [ { "tag": "b", "area": "holding", "addr": 2 } ] } ] })json";
        std::ofstream(dir.dir / "project.local.json") << R"json({ "drivers": { "modbus_tcp": { "host": "192.168.0.10" }, "modbus_tcp#2": { "host": "192.168.0.20" } } })json";
    }
    static std::vector<std::string> said;
    said.clear();
    set_log_sink([](LogLevel, const std::string& m) { said.push_back(m); });
    Project p;
    const bool loaded = p.load((dir.dir / "project.json").generic_string());
    set_log_sink(nullptr);
    REQUIRE(loaded);
    const json* dl = p.drivers_config();
    REQUIRE(dl);
    CHECK(jstr((*dl)[0], "host", "") == "192.168.0.10");
    CHECK(jstr((*dl)[1], "host", "") == "10.0.0.2");               // (not PLC A's address)
    int unmatched = 0;
    for(const std::string& l : said) {
        if(l.find("settings for 'modbus_tcp#2' match no driver - kept, not used") != std::string::npos) unmatched++;
        CHECK(l.find("settings for 'modbus_tcp' match no driver") == std::string::npos);
    }
    CHECK(unmatched == 1);
}
