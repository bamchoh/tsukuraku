// Alarm management (ISA-18.2 / IEC 62682): suppression by design and shelving by an operator (alarm.hpp,
// alarm_view.hpp).
#include <doctest.h>
#include "alarm.hpp"
#include "alarm_view.hpp"
#include "lvgl_fixture.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "ui.hpp"
#include "users.hpp"

#include <atomic>
#include <filesystem>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct Fixture {
    Runtime rt;
    fs::path dir;
    int64_t now = 1'800'000'000'000;                     // the clock shelving runs on
    Fixture()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_alarm_shelve_test_" + std::to_string(n++));
        fs::remove_all(dir);
        fs::create_directories(dir);
        alarms().set_clock([this] { return now; });
    }
    ~Fixture()
    {
        alarms().set_clock(nullptr);
        alarms().clear();
        project().stop_logs();
        users().clear();
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    int load(const char* cfg)
    {
        json c = json::parse(cfg);
        return alarms().load(&c, dir.generic_string());
    }
};

std::vector<std::string> events_of(const std::string& name)
{
    std::vector<std::string> out;
    for(const AlarmEvent& e : alarms().query()) if(e.name == name) out.push_back(e.event + (e.user.empty() ? "" : ":" + e.user));
    return out;
}
double tagnum(const char* name) { Tag* t = tags().find(name); return t ? t->get_number() : -999; }

const char* kCfg = R"~({ "shelve_minutes": [30, 60], "items": [
    { "name": "low_flow", "tag": "flow", "condition": "lt", "value": 5, "message": "Flow low",
      "suppress_tag": "running", "suppress_condition": "eq", "suppress_value": 0 },
    { "name": "hot", "tag": "temp", "condition": "gt", "value": 50, "message": "Too hot", "severity": "critical" },
    { "name": "estop", "tag": "estop", "message": "Emergency stop", "severity": "critical", "shelvable": false } ] })~";

} // namespace

TEST_SUITE("functional suitability") {

TEST_CASE("alarm suppression: not raised while the machine is stopped; recorded once; raised when it runs")
{
    Fixture f;
    Tag* flow = f.rt.tag("flow", TagType::Float, 0);
    Tag* running = f.rt.tag("running", TagType::Bool, 0);
    f.rt.tag("temp", TagType::Float, 20);
    f.rt.tag("estop", TagType::Bool, 0);
    REQUIRE(f.load(kCfg) == 3);
    f.rt.advance(1600);
    CHECK_FALSE(alarms().active("low_flow"));               // stopped: no flow is normal
    flow->set_number(1, nullptr); f.rt.pump();
    flow->set_number(0, nullptr); f.rt.pump();
    CHECK_FALSE(alarms().active("low_flow"));
    CHECK(events_of("low_flow") == std::vector<std::string>{ "suppressed" });     // once, while it holds
    auto st = alarms().status("low_flow");
    REQUIRE(st);
    CHECK(st->suppressed);

    running->set_number(1, nullptr); f.rt.pump();          // running, and still no flow: an alarm
    CHECK(alarms().active("low_flow"));
    CHECK_FALSE(alarms().status("low_flow")->acked);
    running->set_number(0, nullptr); f.rt.pump();          // stopped again: cleared at once
    CHECK_FALSE(alarms().active("low_flow"));
    CHECK(events_of("low_flow") == std::vector<std::string>{ "suppressed", "raised", "cleared", "suppressed" });
}

TEST_CASE("alarm shelving: acknowledged and cleared; listed as shelved; not raised; back by hand as a new alarm")
{
    Fixture f;
    f.rt.tag("flow", TagType::Float, 10);
    f.rt.tag("running", TagType::Bool, 1);
    Tag* temp = f.rt.tag("temp", TagType::Float, 20);
    f.rt.tag("estop", TagType::Bool, 0);
    REQUIRE(f.load(kCfg) == 3);
    f.rt.advance(1600);
    temp->set_number(60, nullptr); f.rt.pump();
    REQUIRE(alarms().active("hot"));
    CHECK(tagnum("sys.alarm.unacked") == 1);

    CHECK_FALSE(alarms().shelve("hot", 0, "bob"));          // a time of 1 .. 1440 minutes
    CHECK_FALSE(alarms().shelve("estop", 30, "bob"));       // not shelvable
    CHECK_FALSE(alarms().shelve("nope", 30, "bob"));
    REQUIRE(alarms().shelve("hot", 30, "bob", "sensor being replaced"));
    CHECK_FALSE(alarms().shelve("hot", 30, "bob"));         // already
    CHECK_FALSE(alarms().active("hot"));
    CHECK(tagnum("sys.alarm.active") == 0);
    CHECK(tagnum("sys.alarm.unacked") == 0);
    CHECK(tagnum("sys.alarm.shelved") == 1);
    auto cur = alarms().current();
    REQUIRE(cur.size() == 1);                               // not hidden
    CHECK(cur[0].shelved);
    CHECK(cur[0].shelved_by == "bob");
    CHECK(cur[0].shelve_reason == "sensor being replaced");
    CHECK(cur[0].shelved_until_ms == f.now + 30 * 60000);
    CHECK(events_of("hot") == std::vector<std::string>{ "raised", "acked:bob", "shelved:bob", "cleared", "suppressed:bob" });

    temp->set_number(70, nullptr); f.rt.pump();            // still: nothing more
    CHECK(events_of("hot").size() == 5);
    temp->set_number(20, nullptr); f.rt.pump();
    temp->set_number(70, nullptr); f.rt.pump();            // the condition again: recorded, not raised
    CHECK_FALSE(alarms().active("hot"));
    CHECK(events_of("hot").back() == "suppressed:bob");

    REQUIRE(alarms().unshelve("hot", "carol"));
    CHECK_FALSE(alarms().unshelve("hot", "carol"));
    CHECK(alarms().active("hot"));                          // it holds: a new alarm, to acknowledge
    CHECK_FALSE(alarms().status("hot")->acked);
    CHECK(tagnum("sys.alarm.shelved") == 0);
    CHECK(events_of("hot").back() == "raised");
}

TEST_CASE("alarm shelving: it comes back by itself when the time is up, also over a restart")
{
    Fixture f;
    f.rt.tag("flow", TagType::Float, 10);
    f.rt.tag("running", TagType::Bool, 1);
    Tag* temp = f.rt.tag("temp", TagType::Float, 60);
    f.rt.tag("estop", TagType::Bool, 0);
    REQUIRE(f.load(kCfg) == 3);
    f.rt.advance(1600);
    REQUIRE(alarms().active("hot"));
    REQUIRE(alarms().shelve("hot", 60, "bob"));
    f.now += 30 * 60000;
    f.rt.advance(1100);
    CHECK(alarms().status("hot")->shelved);                 // half the time

    REQUIRE(f.load(kCfg) == 3);                             // a restart: still shelved, still not raised
    f.rt.advance(1600);
    CHECK(alarms().status("hot")->shelved);
    CHECK_FALSE(alarms().active("hot"));

    f.now += 31 * 60000;                                    // the time is up
    f.rt.advance(1100);
    CHECK_FALSE(alarms().status("hot")->shelved);
    CHECK(alarms().active("hot"));
    const auto ev = events_of("hot");
    CHECK(std::find(ev.begin(), ev.end(), "unshelved") != ev.end());   // (no user: the time ran out)
    temp->set_number(20, nullptr); f.rt.pump();
}

TEST_CASE("alarm shelving: a reason of the list is needed when the project has reasons")
{
    Fixture f;
    f.rt.tag("temp", TagType::Float, 60);
    REQUIRE(f.load(R"~({ "shelve_reasons": ["Maintenance", "Sensor fault"],
        "items": [ { "name": "hot", "tag": "temp", "condition": "gt", "value": 50 } ] })~") == 1);
    f.rt.advance(1600);
    CHECK(alarms().shelve_reasons().size() == 2);
    CHECK(alarms().shelve_minutes() == std::vector<int>{ 30, 60, 480 });     // (the default choices)
    CHECK_FALSE(alarms().shelve("hot", 30, "bob"));
    CHECK_FALSE(alarms().shelve("hot", 30, "bob", "because"));
    CHECK(alarms().shelve("hot", 30, "bob", "Maintenance"));
}

} // TEST_SUITE

TEST_SUITE("usability") {

TEST_CASE("alarm list: holding a row offers the shelving times; a choice shelves it; tapping a shelved row brings it back")
{
    Fixture f;
    f.rt.tag("flow", TagType::Float, 10);
    f.rt.tag("running", TagType::Bool, 1);
    f.rt.tag("temp", TagType::Float, 60);
    f.rt.tag("estop", TagType::Bool, 0);
    REQUIRE(f.load(kCfg) == 3);
    f.rt.advance(1600);
    json scr = json::parse(R"~({ "name": "al", "children": [ { "type": "alarm_list", "w": 600, "h": 300 } ] })~");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("al", "none"));
    f.rt.advance(300);
    lv_obj_t* list = lv_obj_get_child(lv_screen_active(), 0);
    lv_obj_t* row = lv_obj_get_child(lv_obj_get_child(list, 0), 0);
    lv_obj_send_event(row, LV_EVENT_LONG_PRESSED, nullptr);
    REQUIRE(lv_obj_get_child_count(lv_layer_top()) == 1);  // the dialog
    lv_obj_t* box = lv_obj_get_child(lv_obj_get_child(lv_layer_top(), 0), 0);
    lv_obj_t* buttons = lv_obj_get_child(box, -1);              // (the last row)
    REQUIRE(lv_obj_get_child_count(buttons) == 3);          // Cancel, 30 min, 1 h
    CHECK(std::string(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(buttons, 2), 0))).find('1') == 0);
    lv_obj_send_event(lv_obj_get_child(buttons, 1), LV_EVENT_CLICKED, nullptr);   // 30 min
    f.rt.advance(300);
    CHECK(alarms().status("hot")->shelved);
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);     // closed

    row = lv_obj_get_child(lv_obj_get_child(list, 0), 0);  // the shelved row: a tap offers to bring it back
    lv_obj_send_event(row, LV_EVENT_CLICKED, nullptr);
    REQUIRE(lv_obj_get_child_count(lv_layer_top()) == 1);
    box = lv_obj_get_child(lv_obj_get_child(lv_layer_top(), 0), 0);
    buttons = lv_obj_get_child(box, -1);
    lv_obj_send_event(lv_obj_get_child(buttons, 1), LV_EVENT_CLICKED, nullptr);   // Bring back now
    f.rt.advance(300);
    CHECK_FALSE(alarms().status("hot")->shelved);
    CHECK(alarms().active("hot"));
}

} // TEST_SUITE
