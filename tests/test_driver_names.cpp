// The names of the drivers (driver_names: two of one name are "x" and "x#2") and a driver of the project that does not
// run (its settings cannot be used, it did not start): what the screen, the writes and the alarms make of them.
// Review 6, Q2-1 and Q2-3.
#include <doctest.h>
#include <atomic>
#include <cstdint>
#include <filesystem>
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

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {
struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> counter{ 0 };
        dir = fs::temp_directory_path() / ("hml_driver_names_test_" + std::to_string(counter++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempDir()
    {
        project().stop_logs();
        users().clear();
        std::error_code ec;
        fs::remove_all(dir, ec);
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

TEST_CASE("driver names: two of one name are \"x\" and \"x#2\" - one rule for the runtime, the alarms, the tags and the settings on the device (review 6, Q2-1)" * doctest::test_suite("safety"))
{
    const json arr = json::parse(R"([
        { "type": "modbus_tcp", "map": [ { "tag": "a" } ] },
        { "type": "modbus_tcp", "map": [ { "tag": "b" } ] },
        { "type": "slmp", "name": "plc" },
        { "type": "fins", "name": "plc", "enabled": false },
        { "type": "s7", "name": "plc" },
        { "type": "modbus_rtu" },
        { "name": 5 } ])");
    // the first of a name keeps it (a driver alone with its name: its alarm, its settings on the device stay where they were);
    // a disabled one counts too - switching it off moves no other name
    CHECK(driver_names(&arr) == std::vector<std::string>{ "modbus_tcp", "modbus_tcp#2", "plc", "plc#2", "plc#3", "modbus_rtu", "driver" });
    CHECK(driver_keys(&arr) == driver_names(&arr));               // (project.local.json, System > Driver)
    CHECK(driver_names(nullptr).empty());
    // a name written "x#2" by hand is not made a second time
    const json hand = json::parse(R"([ { "type": "s7" }, { "type": "s7", "name": "s7#2" }, { "type": "s7" } ])");
    CHECK(driver_names(&hand) == std::vector<std::string>{ "s7", "s7#2", "s7#3" });
    // the tags' devices and the "No connection" alarms go by these names
    bool b_found = false;
    for(const auto& [tag, drv] : transfer_tag_drivers(&arr)) if(tag == "b") { CHECK(drv == "modbus_tcp#2"); b_found = true; }
    CHECK(b_found);
    for(const auto& [tag, drvs] : tag_feed_drivers(&arr)) if(tag == "b") CHECK(drvs == std::vector<std::string>{ "modbus_tcp#2" });
    std::vector<std::string> alarm_names;
    for(const json& a : comm_alarm_items(&arr)) alarm_names.push_back(a["name"].get<std::string>());
    CHECK(alarm_names == std::vector<std::string>{ "comm.modbus_tcp", "comm.modbus_tcp#2", "comm.plc", "comm.plc#3", "comm.modbus_rtu" });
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
    CHECK(tag_feed_offline(*t));                                  // greyed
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
