// "Nobody holds the button, and the PLC's jog is still ON" (issue #452): a held button's "held_feedback" raises the
// alarm "held.<tag>" when the tag stays ON while none of the widgets that name it is held (held_feedback.hpp).
#include <doctest.h>
#include "alarm.hpp"
#include "alarm_view.hpp"
#include "driver.hpp"
#include "held_feedback.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct Finger {
    lv_indev_t* indev = nullptr;
    lv_point_t  point{ 0, 0 };
    bool        pressed = false;
    static void read(lv_indev_t* i, lv_indev_data_t* d)
    {
        auto* self = static_cast<Finger*>(lv_indev_get_user_data(i));
        d->point = self->point;
        d->state = self->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    }
    Finger()
    {
        indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, &Finger::read);
        lv_indev_set_user_data(indev, this);
    }
    ~Finger() { lv_indev_delete(indev); }
    void on(lv_obj_t* obj)
    {
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        point = { (a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2 };
        pressed = true;
    }
};

// Two jog buttons for one command (two panels of one machine): both name the PLC's "jog active".
const char* kScreen = R"json({ "name": "s", "children": [
    { "type": "button", "x": 20, "y": 20, "w": 120, "h": 60, "text": "JOG A", "held_feedback": "fb",
      "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
    { "type": "button", "x": 200, "y": 20, "w": 120, "h": 60, "text": "JOG B", "held_feedback": { "tag": "fb", "after_ms": 3000 },
      "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } } ] })json";

struct Jog {
    Runtime rt;
    fs::path dir;
    Tag *cmd, *fb;
    lv_obj_t *a = nullptr, *b = nullptr;
    Finger f1, f2;
    explicit Jog(std::vector<HeldFeedback> held = { { "fb", 2000, true }, { "fb", 3000, true } }, const char* section = R"({ "items": [] })")
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_held_feedback_test_" + std::to_string(n++));
        fs::remove_all(dir);
        fs::create_directories(dir);
        cmd = rt.tag("cmd", TagType::Bool, 0);
        fb = rt.tag("fb", TagType::Bool, 0);
        lv_obj_t* s = ui().build_screen(json::parse(kScreen), "");
        REQUIRE(s != nullptr);
        REQUIRE(ui().show_screen("s", "none"));
        a = lv_obj_get_child(s, 0);
        b = lv_obj_get_child(s, 1);
        const json c = section ? json::parse(section) : json();
        alarms().load(section ? &c : nullptr, dir.generic_string(), false, nullptr, &held);
        rt.advance(1600);                                       // (a tag no driver reads: the alarms wait for a value)
    }
    ~Jog()
    {
        f1.pressed = f2.pressed = false;
        rt.advance(50);
        alarms().clear();
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    void set_fb(bool on) { fb->set_number(on ? 1 : 0, nullptr); rt.pump(); }
    bool raised() const { return alarms().active("held.fb"); }
};

std::vector<std::string> events_of(const std::string& name)
{
    std::vector<std::string> out;
    for(const AlarmEvent& e : alarms().query()) if(e.name == name) out.push_back(e.event);
    return out;
}

} // namespace

TEST_SUITE("safety") {

TEST_CASE("held feedback: ON while nobody holds the button - raised after the delay, not before; critical, with the tag in its text")
{
    Jog j;
    REQUIRE(alarms().count() == 1);                              // two buttons, one feedback tag: one alarm
    CHECK_FALSE(j.raised());
    j.set_fb(true);
    j.rt.advance(1900);
    CHECK_FALSE(j.raised());                                     // the shortest after_ms of the two: 2000
    j.rt.advance(300);
    CHECK(j.raised());
    const auto st = alarms().status("held.fb");
    REQUIRE(st);
    CHECK(st->severity == "critical");
    CHECK(st->message == held_feedback_message("fb"));
    CHECK(st->message == "fb is ON while nobody holds the button");
    CHECK_FALSE(st->shelvable);                                  // (critical: as the "No connection" alarm)
}

TEST_CASE("held feedback: not raised while the button is held; the delay counts from the release")
{
    Jog j;
    j.f1.on(j.a);
    j.rt.advance(100);
    REQUIRE(j.cmd->get_number() == 1);
    j.set_fb(true);                                              // the PLC jogs: as it should
    j.rt.advance(10000);
    CHECK_FALSE(j.raised());
    j.f1.pressed = false;                                        // let go: the PLC must stop now
    j.rt.advance(1800);
    CHECK_FALSE(j.raised());
    j.rt.advance(400);
    CHECK(j.raised());
}

TEST_CASE("held feedback: the PLC follows the release in time - nothing is raised")
{
    Jog j;
    j.f1.on(j.a);
    j.rt.advance(100);
    j.set_fb(true);
    j.rt.advance(500);
    j.f1.pressed = false;
    j.rt.advance(300);
    j.set_fb(false);                                             // (the PLC's scan: a moment after the release)
    j.rt.advance(5000);
    CHECK_FALSE(j.raised());
    CHECK(events_of("held.fb").empty());
}

TEST_CASE("held feedback: cleared when the feedback goes OFF - holding the button again does not clear it")
{
    Jog j;
    j.set_fb(true);
    j.rt.advance(2200);
    REQUIRE(j.raised());
    j.f1.on(j.a);                                                // somebody holds it: the PLC still says ON
    j.rt.advance(500);
    CHECK(j.raised());
    j.f1.pressed = false;
    j.rt.advance(100);
    CHECK(j.raised());
    j.set_fb(false);
    CHECK_FALSE(j.raised());
    CHECK(events_of("held.fb") == std::vector<std::string>{ "raised", "cleared" });
}

TEST_CASE("held feedback: two buttons on one feedback - nobody holds means neither of them")
{
    Jog j;
    j.f1.on(j.a);
    j.f2.on(j.b);
    j.rt.advance(100);
    j.set_fb(true);
    j.f1.pressed = false;                                        // A is let go, B is still held
    j.rt.advance(5000);
    CHECK_FALSE(j.raised());
    j.f2.pressed = false;
    j.rt.advance(1900);
    CHECK_FALSE(j.raised());
    j.rt.advance(300);
    CHECK(j.raised());
}

TEST_CASE("held feedback: while the feedback has no value (device away, no read) it is neither raised nor cleared")
{
    Jog j;
    bool none = false;
    auto watch = [&] { alarms().watch_unchecked([&](const Tag& t) { return none && &t == j.fb; }); };
    j.set_fb(true);
    none = true;
    watch();                                                     // its device gives no value now
    j.rt.advance(5000);
    CHECK_FALSE(j.raised());                                     // not raised on a value from before
    CHECK(alarms().unchecked_count() == 1);                      // ... it counts as "not checked"
    none = false;
    watch();                                                     // a value again: the delay starts now
    j.rt.advance(1900);
    CHECK_FALSE(j.raised());
    j.rt.advance(300);
    REQUIRE(j.raised());
    none = true;
    watch();
    j.set_fb(false);                                             // (what the tag holds while there is no value)
    j.rt.advance(1000);
    CHECK(j.raised());                                           // not cleared either
    none = false;
    watch();
    CHECK_FALSE(j.raised());                                     // the value says OFF: cleared
}

TEST_CASE("held feedback: refused by the device - not checked")
{
    Jog j;
    j.fb->set_device_refused(true);
    j.set_fb(true);
    j.rt.advance(5000);
    CHECK_FALSE(j.raised());
    j.fb->set_device_refused(false);
}

TEST_CASE("held feedback: \"enabled\": false or false - no alarm (the tag is kept on the widget)")
{
    const json off1 = json::parse(R"({ "tag": "fb", "enabled": false })");
    auto f = parse_held_feedback(off1);
    REQUIRE(f);
    CHECK(f->tag == "fb");
    CHECK_FALSE(f->enabled);
    CHECK_FALSE(parse_held_feedback(json(false)));
    CHECK_FALSE(parse_held_feedback(json::parse(R"({ "after_ms": 100 })")));
    CHECK(parse_held_feedback(json("fb"))->after_ms == kHeldFeedbackMs);
    Jog j({ *f });
    CHECK(alarms().count() == 0);
    j.set_fb(true);
    j.rt.advance(5000);
    CHECK_FALSE(j.raised());
}

TEST_CASE("held feedback: a project without \"alarms\" - no alarm")
{
    Jog j({ { "fb", 2000, true } }, nullptr);
    CHECK(alarms().count() == 0);
    j.set_fb(true);
    j.rt.advance(5000);
    CHECK_FALSE(j.raised());
}

TEST_CASE("held feedback: the text of the alarm follows the language of the system screens")
{
    Runtime rt;
    const std::string ja = held_feedback_message_in("ja", "fb");
    CHECK(ja != held_feedback_message_in("en", "fb"));
    CHECK(ja.find("fb") != std::string::npos);
    for(const std::string& lang : system_languages()) CHECK(held_feedback_message_in(lang, "fb").find("fb") != std::string::npos);
    set_system_language("en");
    CHECK(alarm_message_shown("held.fb", ja) == "fb is ON while nobody holds the button");
    CHECK(alarm_message_shown("held.fb", "my own text") == "my own text");
}

TEST_CASE("held feedback: the project's screens are read when the alarms are loaded - every held button, also on a screen not shown yet")
{
    Runtime rt;
    static std::atomic<int> n{ 0 };
    const fs::path dir = fs::temp_directory_path() / ("hml_held_feedback_project_" + std::to_string(n++));
    fs::remove_all(dir);
    fs::create_directories(dir / "screens");
    std::ofstream(dir / "project.json", std::ios::binary) << R"json({ "start_screen": "a", "screens": [ "screens/a.json", "screens/b.json" ],
      "tags": [ { "name": "cmd", "type": "bool" }, { "name": "fb", "type": "bool" }, { "name": "fb2", "type": "bool" }, { "name": "fb3", "type": "bool" } ],
      "alarms": { "items": [] } })json";
    std::ofstream(dir / "screens" / "a.json", std::ios::binary) << R"json({ "name": "a", "children": [ { "type": "label", "text": "a" } ] })json";
    std::ofstream(dir / "screens" / "b.json", std::ios::binary) << R"json({ "name": "b", "children": [ { "type": "panel", "children": [
      { "type": "button", "held_feedback": "fb", "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
      { "type": "button", "held_feedback": { "tag": "fb2", "enabled": false }, "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
      { "type": "button", "held_feedback": "fb3", "on_click": { "action": "toggle", "tag": "cmd" } } ] } ] })json";
    REQUIRE(project().load((dir / "project.json").generic_string()));
    project().start_logs();
    CHECK(alarms().status("held.fb"));
    CHECK_FALSE(alarms().status("held.fb2"));                    // switched off on its widget
    CHECK_FALSE(alarms().status("held.fb3"));                    // not a held button
    project().stop_logs();
    project().unload();
    std::error_code ec;
    fs::remove_all(dir, ec);
}

} // TEST_SUITE

namespace {
// A PLC driver without a PLC: its link and its rounds of reading are the test's.
class FakeLink final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    void up() { link_set(true); }
    void down() { link_set(false); }
    void read_once() { link_polled(); }
};
} // namespace

TEST_SUITE("safety") {

TEST_CASE("held feedback: the driver's link goes - no value at once (not after the grace time of comm_watch), and again after a reconnect until the device was read")
{
    Jog j;
    auto p = std::make_unique<FakeLink>();
    p->set_name("plc");
    FakeLink* plc = p.get();
    plc->up();
    plc->read_once();
    drivers().add(std::move(p));
    j.fb->set_device_driver("plc");
    j.f1.on(j.a);
    j.rt.advance(100);
    j.set_fb(true);                                              // jogging, as it should
    j.rt.advance(500);
    plc->down();                                                 // the connection goes ...
    j.f1.pressed = false;                                        // ... as the button is let go: the OFF is not sent
    j.rt.advance(5000);
    CHECK_FALSE(j.raised());                                     // ON is the last value read, not the PLC's now
    plc->up();                                                   // back, the device not read yet
    j.rt.advance(3000);
    CHECK_FALSE(j.raised());
    plc->read_once();                                            // read: still ON - it is the PLC's now
    j.rt.advance(1800);
    CHECK_FALSE(j.raised());                                     // (the delay starts with the value)
    j.rt.advance(500);
    REQUIRE(j.raised());
    plc->down();
    j.set_fb(false);                                             // (whatever the tag holds while the link is down)
    j.rt.advance(1000);
    CHECK(j.raised());                                           // not cleared on it either
    plc->up();
    plc->read_once();
    j.rt.advance(300);
    CHECK_FALSE(j.raised());                                     // read: OFF
    j.fb->set_device_driver("");
}

TEST_CASE("held feedback: the screens are built again (F5, reload) - a held button that got or lost its held_feedback is followed at once")
{
    Runtime rt;
    static std::atomic<int> n{ 0 };
    const fs::path dir = fs::temp_directory_path() / ("hml_held_feedback_reload_" + std::to_string(n++));
    fs::remove_all(dir);
    fs::create_directories(dir / "screens");
    auto screen = [&](const std::string& hf) {
        std::ofstream(dir / "screens" / "a.json", std::ios::binary) << R"json({ "name": "a", "children": [ { "type": "button", )json" + hf
            + R"json( "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } } ] })json";
    };
    std::ofstream(dir / "project.json", std::ios::binary) << R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "cmd", "type": "bool" }, { "name": "fb", "type": "bool" }, { "name": "fb2", "type": "bool" } ],
      "alarms": { "items": [] } })json";
    screen(R"("held_feedback": "fb",)");
    REQUIRE(project().load((dir / "project.json").generic_string()));
    project().start_logs();
    REQUIRE(project().build_screens() == 1);
    CHECK(alarms().status("held.fb"));
    screen(R"("held_feedback": "fb2",)");                         // another feedback tag
    project().build_screens();
    CHECK_FALSE(alarms().status("held.fb"));
    CHECK(alarms().status("held.fb2"));
    // the new one works: ON while nobody holds it
    tags().find("fb2")->set_number(1, nullptr);
    rt.advance(1600 + 2300);
    CHECK(alarms().active("held.fb2"));
    screen("");                                                   // the button lost it
    project().build_screens();
    CHECK_FALSE(alarms().status("held.fb2"));
    screen(R"("held_feedback": "fb",)");
    project().build_screens();
    CHECK(alarms().status("held.fb"));
    project().stop_logs();
    project().unload();
    std::error_code ec;
    fs::remove_all(dir, ec);
}

TEST_CASE("held feedback: the PLC was read before the alarms were loaded (the HMI started again, F5 added it) - its ON is looked at; the delay counts from the load")
{
    Runtime rt;
    static std::atomic<int> n{ 0 };
    const fs::path dir = fs::temp_directory_path() / ("hml_held_feedback_early_" + std::to_string(n++));
    fs::remove_all(dir);
    fs::create_directories(dir);
    rt.tag("cmd", TagType::Bool, 0);
    Tag* fb = rt.tag("fb", TagType::Bool, 0);
    auto p = std::make_unique<FakeLink>();
    p->set_name("plc");
    FakeLink* plc = p.get();
    plc->up();
    drivers().add(std::move(p));
    fb->set_device_driver("plc");
    fb->set_device_fed(true);
    REQUIRE(ui().build_screen(json::parse(kScreen), "") != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    // the PLC holds the jog and was read before anything of the alarms is there
    plc->read_once();
    fb->set_number_from_device(1, plc);
    rt.pump();
    plc->read_once();
    const json section = json::parse(R"({ "items": [] })");
    auto read_for = [&](uint32_t ms) { for(uint32_t t = 0; t < ms; t += 100) { plc->read_once(); rt.advance(100); } };
    for(const std::string how : { "start", "F5" }) {
        CAPTURE(how);
        fs::create_directories(dir / how);
        if(how == "F5") {
            // the screens had no held_feedback; F5 brings it (the alarms are loaded again)
            alarms().load(&section, (dir / how).generic_string(), false, nullptr, nullptr);
            read_for(500);
            CHECK_FALSE(alarms().status("held.fb"));
        }
        const std::vector<HeldFeedback> held = { { "fb", 2000, true } };
        alarms().load(&section, (dir / how).generic_string(), false, nullptr, &held);
        read_for(1500);
        CHECK_FALSE(alarms().active("held.fb"));                // (the delay: from the load)
        read_for(1500);
        CHECK(alarms().active("held.fb"));                      // never, before: the first look waited for a read and nothing looked again
        alarms().clear();
    }
    fb->set_device_driver("");
    ui().unload_all();
    drivers().stop_all();
    std::error_code ec;
    fs::remove_all(dir, ec);
}

} // TEST_SUITE
