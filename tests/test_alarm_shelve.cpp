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
#include <cmath>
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
    { "name": "hot", "tag": "temp", "condition": "gt", "value": 50, "message": "Too hot", "severity": "error" },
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

TEST_CASE("alarm flood: flood_count raises within flood_minutes is a flood; recorded; over when the window holds less than half")
{
    Fixture f;
    std::string items;
    std::vector<Tag*> tg;
    for(int i = 0; i < 8; i++) {
        tg.push_back(f.rt.tag(("b" + std::to_string(i)).c_str(), TagType::Bool, 0));
        items += std::string(i ? "," : "") + R"({ "name": "a)" + std::to_string(i) + R"(", "tag": "b)" + std::to_string(i) + R"(" })";
    }
    const std::string cfg = R"({ "flood_count": 5, "flood_minutes": 10, "items": [)" + items + "] }";
    REQUIRE(f.load(cfg.c_str()) == 8);
    f.rt.advance(1600);
    for(int i = 0; i < 4; i++) { tg[i]->set_number(1, nullptr); f.rt.pump(); f.now += 1000; }
    CHECK_FALSE(alarms().flood());
    CHECK(tagnum("sys.alarm.flood") == 0);
    tg[4]->set_number(1, nullptr); f.rt.pump();
    CHECK(alarms().flood());
    CHECK(tagnum("sys.alarm.flood") == 1);
    REQUIRE(events_of("(flood)") == std::vector<std::string>{ "flood" });
    tg[5]->set_number(1, nullptr); f.rt.pump();             // more in the flood
    f.now += 5 * 60000;
    f.rt.advance(1100);
    CHECK(alarms().flood());                                // still 6 in the window
    f.now += 6 * 60000;                                     // the first ones leave the window
    f.rt.advance(1100);
    CHECK_FALSE(alarms().flood());
    CHECK(tagnum("sys.alarm.flood") == 0);
    CHECK(events_of("(flood)") == std::vector<std::string>{ "flood", "flood_end" });
    std::string end_value;
    for(const AlarmEvent& e : alarms().query()) if(e.event == "flood_end") end_value = e.value;
    CHECK(end_value == "6");                                // the raises during the flood
    CHECK(alarms().status("(flood)") == std::nullopt);      // (not an alarm of its own)

    // alarms that need no acknowledgement are messages: not counted
    std::string quiet;
    for(int i = 0; i < 8; i++) quiet += std::string(i ? "," : "") + R"({ "name": "a)" + std::to_string(i) + R"(", "tag": "b)" + std::to_string(i) + R"(", "ack": false })";
    for(Tag* t : tg) { t->set_number(0, nullptr); }
    f.rt.pump();
    REQUIRE(f.load((R"({ "flood_count": 5, "items": [)" + quiet + "] }").c_str()) == 8);
    f.rt.advance(1600);
    for(Tag* t : tg) { t->set_number(1, nullptr); f.rt.pump(); }
    CHECK_FALSE(alarms().flood());

    REQUIRE(f.load(R"({ "flood_count": 0, "items": [ { "name": "a0", "tag": "b0" } ] })") == 1);
    CHECK(alarms().flood_count() == 0);                     // 0 = off
}

TEST_CASE("alarm first-out: the first alarm of a group is marked; those that follow are not; a new start marks again")
{
    Fixture f;
    Tag* trip = f.rt.tag("trip", TagType::Bool, 0);
    Tag* press = f.rt.tag("press", TagType::Bool, 0);
    Tag* other = f.rt.tag("other", TagType::Bool, 0);
    REQUIRE(f.load(R"({ "items": [
        { "name": "pump_trip", "tag": "trip", "first_out": "pump1" },
        { "name": "pump_pressure", "tag": "press", "first_out": "pump1" },
        { "name": "other", "tag": "other" } ] })") == 3);
    f.rt.advance(1600);
    press->set_number(1, nullptr); f.rt.pump();
    trip->set_number(1, nullptr); f.rt.pump();
    other->set_number(1, nullptr); f.rt.pump();
    CHECK(alarms().status("pump_pressure")->first_out);
    CHECK_FALSE(alarms().status("pump_trip")->first_out);
    CHECK_FALSE(alarms().status("other")->first_out);      // (no group)
    // all of the group gone (cleared and acknowledged): the next one is first again
    press->set_number(0, nullptr); trip->set_number(0, nullptr); f.rt.pump();
    alarms().ack_all("op");
    trip->set_number(1, nullptr); f.rt.pump();
    press->set_number(1, nullptr); f.rt.pump();
    CHECK(alarms().status("pump_trip")->first_out);
    CHECK_FALSE(alarms().status("pump_pressure")->first_out);
}

} // TEST_SUITE

TEST_SUITE("usability") {

TEST_CASE("alarm list in a flood: a red line with the number, the most severe and the oldest first, 1ST on the first-out")
{
    Fixture f;
    Tag* w1 = f.rt.tag("w1", TagType::Bool, 0);
    Tag* c1 = f.rt.tag("c1", TagType::Bool, 0);
    Tag* w2 = f.rt.tag("w2", TagType::Bool, 0);
    REQUIRE(f.load(R"({ "flood_count": 3, "items": [
        { "name": "w1", "tag": "w1", "message": "warn one", "first_out": "g" },
        { "name": "c1", "tag": "c1", "message": "crit one", "severity": "critical", "first_out": "g" },
        { "name": "w2", "tag": "w2", "message": "warn two" } ] })") == 3);
    f.rt.advance(1600);
    json scr = json::parse(R"~({ "name": "al", "children": [ { "type": "alarm_list", "w": 600, "h": 300 } ] })~");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("al", "none"));
    w1->set_number(1, nullptr); f.rt.pump(); f.rt.advance(20);
    c1->set_number(1, nullptr); f.rt.pump(); f.rt.advance(20);
    w2->set_number(1, nullptr); f.rt.pump();
    REQUIRE(alarms().flood());
    f.rt.advance(300);
    lv_obj_t* body = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 0), 0);
    REQUIRE(lv_obj_get_child_count(body) == 4);
    CHECK(std::string(lv_label_get_text(lv_obj_get_child(body, 0))).find("3 alarms") != std::string::npos);
    auto row_text = [&](int i) {
        std::string s;
        lv_obj_t* r = lv_obj_get_child(body, i);
        for(uint32_t k = 0; k < lv_obj_get_child_count(r); k++) s += std::string("|") + lv_label_get_text(lv_obj_get_child(r, static_cast<int32_t>(k)));
        return s;
    };
    CHECK(row_text(1).find("crit one") != std::string::npos);  // the most severe
    CHECK(row_text(2).find("warn one") != std::string::npos);  // then the oldest
    CHECK(row_text(2).find("1ST") != std::string::npos);       // the first of group g
    CHECK(row_text(3).find("warn two") != std::string::npos);
    lv_obj_send_event(lv_obj_get_child(body, 1), LV_EVENT_CLICKED, nullptr);   // a tap acknowledges its own alarm
    CHECK(alarms().status("c1")->acked);
    CHECK_FALSE(alarms().status("w1")->acked);
}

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


TEST_CASE("alarm shelving: a critical alarm cannot be shelved unless its item allows it (review 3 SAF-5)")
{
    Fixture f;
    f.rt.tag("t", TagType::Float, 60);
    REQUIRE(f.load(R"~({ "items": [
        { "name": "fire", "tag": "t", "condition": "gt", "value": 50, "severity": "critical" },
        { "name": "fire_ok", "tag": "t", "condition": "gt", "value": 50, "severity": "critical", "shelvable": true },
        { "name": "warm", "tag": "t", "condition": "gt", "value": 50 } ] })~") == 3);
    f.rt.advance(1600);
    CHECK_FALSE(alarms().shelve("fire", 30, "bob"));
    CHECK(alarms().active("fire"));
    CHECK(alarms().shelve("fire_ok", 30, "bob"));
    CHECK(alarms().shelve("warm", 30, "bob"));
}

TEST_CASE("alarm list: with reasons, none is chosen at first and the times wait for one (review 3 U3)")
{
    Fixture f;
    f.rt.tag("temp", TagType::Float, 60);
    REQUIRE(f.load(R"~({ "shelve_minutes": [30], "shelve_reasons": ["Maintenance", "Sensor fault"],
        "items": [ { "name": "hot", "tag": "temp", "condition": "gt", "value": 50 } ] })~") == 1);
    f.rt.advance(1600);
    json scr = json::parse(R"~({ "name": "al2", "children": [ { "type": "alarm_list", "w": 600, "h": 300 } ] })~");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("al2", "none"));
    f.rt.advance(300);
    lv_obj_t* list = lv_obj_get_child(lv_screen_active(), 0);
    const uint32_t before = lv_obj_get_child_count(lv_layer_top());
    lv_obj_send_event(lv_obj_get_child(lv_obj_get_child(list, 0), 0), LV_EVENT_LONG_PRESSED, nullptr);
    REQUIRE(lv_obj_get_child_count(lv_layer_top()) >= before + 1);   // (the dialog; the list of its dropdown is put there too)
    lv_obj_t* box = lv_obj_get_child(lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(before)), 0);
    lv_obj_t* buttons = lv_obj_get_child(box, -1);
    lv_obj_t* min30 = lv_obj_get_child(buttons, 1);
    lv_obj_t* dd = nullptr;
    for(uint32_t i = 0; i < lv_obj_get_child_count(box) && !dd; i++) {
        lv_obj_t* r = lv_obj_get_child(box, static_cast<int32_t>(i));
        for(uint32_t j = 0; j < lv_obj_get_child_count(r); j++)
            if(lv_obj_check_type(lv_obj_get_child(r, static_cast<int32_t>(j)), &lv_dropdown_class)) dd = lv_obj_get_child(r, static_cast<int32_t>(j));
    }
    REQUIRE(dd);
    CHECK(lv_dropdown_get_selected(dd) == 0);               // "(choose a reason)"
    CHECK(lv_obj_has_state(min30, LV_STATE_DISABLED));
    lv_obj_send_event(min30, LV_EVENT_CLICKED, nullptr);
    CHECK_FALSE(alarms().status("hot")->shelved);
    lv_dropdown_set_selected(dd, 2);
    lv_obj_send_event(dd, LV_EVENT_VALUE_CHANGED, nullptr);
    CHECK_FALSE(lv_obj_has_state(min30, LV_STATE_DISABLED));
    lv_obj_send_event(min30, LV_EVENT_CLICKED, nullptr);
    f.rt.advance(300);
    CHECK(alarms().status("hot")->shelved);
    bool reason = false;
    for(const AlarmEvent& e : alarms().query()) if(e.name == "hot" && e.event == "shelved" && e.value.find("Sensor fault") != std::string::npos) reason = true;
    CHECK(reason);
}

TEST_CASE("alarm dialogs: the button that is not the main one is readable - white on a dark grey, 4.5:1 at least (review 3 U11)")
{
    Fixture f;
    f.rt.tag("flow", TagType::Float, 10);
    f.rt.tag("running", TagType::Bool, 1);
    f.rt.tag("temp", TagType::Float, 60);
    f.rt.tag("estop", TagType::Bool, 0);
    REQUIRE(f.load(kCfg) == 3);
    f.rt.advance(1600);
    open_shelve_dialog("hot");
    REQUIRE(lv_obj_get_child_count(lv_layer_top()) == 1);
    lv_obj_t* box = lv_obj_get_child(lv_obj_get_child(lv_layer_top(), 0), 0);
    lv_obj_t* cancel = lv_obj_get_child(lv_obj_get_child(box, -1), 0);
    auto lum = [](lv_color_t c) {
        auto ch = [](uint8_t v) { const double x = v / 255.0; return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
        return 0.2126 * ch(c.red) + 0.7152 * ch(c.green) + 0.0722 * ch(c.blue);
    };
    const double bg = lum(lv_obj_get_style_bg_color(cancel, LV_PART_MAIN));
    const double fg = lum(lv_obj_get_style_text_color(lv_obj_get_child(cancel, 0), LV_PART_MAIN));
    const double ratio = (std::max(bg, fg) + 0.05) / (std::min(bg, fg) + 0.05);
    CAPTURE(ratio);
    CHECK(ratio >= 4.5);
    lv_obj_clean(lv_layer_top());
}

} // TEST_SUITE
