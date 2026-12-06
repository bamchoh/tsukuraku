// A command that is ON only while a button is pressed must go OFF in the PLC whatever happens to the button, the
// connection or the runtime while it is held; and a write that does not reach the device is said on the screen
// (review 4: S1, S2, S3, S7, S10, S14).
#include <doctest.h>
#include "badge.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "write_watch.hpp"

#include <mutex>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;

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

// A PLC driver as the real ones are, without a PLC: what it would send is in `queue`.
class FakePlc final : public Driver {
public:
    struct W { Tag* tag; double value; };
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return rounds; }
    uint32_t report_lag_ms() const override { return 2000; }
    bool writes_waiting() override { return !queue.empty(); }
    void requeue_write(Tag& t, const Value& v) override { take(t, v); }
    void take(Tag& t, const Value& v) { if(accept_write(t, v)) queue.push_back({ &t, v.num }); }
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this) take(tag, v); }, true);
    }
    void map_write_only(Tag* t) { map(t); set_write_only({ t }); }  // (a row "access": "wo": DriverRegistry::load)
    void connect() { link_set(true); }
    void read_once() { link_polled(); }
    void down() { link_set(false); queue.clear(); }              // (as the drivers do: what waited is gone)
    void report(Tag* t, double v) { t->set_number_from_device(v, this); }        // the device was read: it holds v
    void drop() { for(const W& w : queue) write_dropped(*w.tag, Value::number(w.value)); queue.clear(); }   // the connection went with these waiting
    void misfit() { for(const W& w : queue) refuse_write(w.tag->name(), "does not fit"); queue.clear(); }    // the driver does not send them
    bool rounds = true;                                          // reads in rounds (the PLC drivers) / gets changes sent (opcua_client)
    void answer(WriteResult r = WriteResult::Sent)                // everything in the queue went out (or not)
    {
        for(const W& w : queue) { write_done(*w.tag, Value::number(w.value), r); if(r == WriteResult::Sent) wire.push_back(w); }
        queue.clear();
    }
    std::vector<W> queue, wire;
};

struct Plc {
    FakePlc* d;
    explicit Plc(const char* name = "plc")
    {
        auto p = std::make_unique<FakePlc>();
        p->set_name(name);
        d = p.get();
        d->down();
        drivers().add(std::move(p));
    }
    ~Plc() { d->down(); }                                        // (nothing waits when the registry stops it)
    FakePlc* operator->() { return d; }
    // connected, read once, and the main loop went on: writes are taken
    void up(Runtime& rt) { d->connect(); d->read_once(); for(int i = 0; i < 3; i++) rt.pump(); }
    std::string wire() const { std::string s; for(const auto& w : d->wire) s += w.tag->name() + "=" + std::to_string(static_cast<int>(w.value)) + " "; return s; }
};

const char* kJog = R"json({ "name": "s", "children": [
    { "type": "button", "x": 20, "y": 20, "w": 120, "h": 60, "text": "JOG", "bind": { "enabled": "permit", "visible": "shown" },
      "on_press": { "action": "set", "tag": "cmd", "value": true },
      "on_release": [ { "action": "set", "tag": "cmd", "value": false }, { "action": "inc", "tag": "releases" }, { "action": "goto", "screen": "o" } ] } ] })json";
const char* kOther = R"json({ "name": "o", "children": [ { "type": "label", "text": "other" } ] })json";

struct Jog {
    Runtime rt;
    Tag *cmd, *permit, *shown, *releases;
    lv_obj_t* button = nullptr;
    Finger f;
    Jog()
    {
        cmd = rt.tag("cmd", TagType::Bool, 0);
        permit = rt.tag("permit", TagType::Bool, 1);
        shown = rt.tag("shown", TagType::Bool, 1);
        releases = rt.tag("releases", TagType::Int, 0);
        lv_obj_t* s = ui().build_screen(json::parse(kJog), "");
        REQUIRE(s != nullptr);
        REQUIRE(ui().build_screen(json::parse(kOther), "") != nullptr);
        REQUIRE(ui().show_screen("s", "none"));
        button = lv_obj_get_child(s, 0);
        rt.advance(50);
    }
    void press()
    {
        f.on(button);
        rt.advance(100);
        REQUIRE(cmd->get_number() == 1);
    }
    // the release ran once, and the finger that comes up later does not run it again
    void check_released_once()
    {
        CHECK(cmd->get_number() == 0);
        CHECK(releases->get_number() == 1);
        f.pressed = false;
        rt.advance(100);
        CHECK(releases->get_number() == 1);
        CHECK(cmd->get_number() == 0);
    }
};
} // namespace

TEST_SUITE("safety") {

// ---------------------------------------------------------------- S2: the button is taken from under the finger

TEST_CASE("held button: disabled while it is pressed - on_release runs at once, once, and changes no screen")
{
    Jog j;
    j.press();
    j.permit->set_number(0, nullptr);                            // "bind.enabled" (and "level" after a logout: the same state)
    j.rt.advance(60);
    CHECK(ui().current_screen().value_or("") == "s");                         // (the "goto" of on_release is for a finger that was lifted)
    j.check_released_once();
    CHECK(ui().current_screen().value_or("") == "s");

    // the next press is an ordinary one again
    j.permit->set_number(1, nullptr);
    j.rt.advance(60);
    j.press();
    j.f.pressed = false;
    j.rt.advance(100);
    CHECK(j.cmd->get_number() == 0);
    CHECK(j.releases->get_number() == 2);
    CHECK(ui().current_screen().value_or("") == "o");
}

TEST_CASE("held button: hidden while it is pressed - on_release runs")
{
    Jog j;
    j.press();
    j.shown->set_number(0, nullptr);                             // "bind.visible"
    j.rt.advance(60);
    j.check_released_once();
}

TEST_CASE("held button: its screen is left while it is pressed - on_release runs")
{
    Jog j;
    j.press();
    REQUIRE(ui().show_screen("o", "none"));                      // (a script, a schedule, a logout did it)
    j.rt.advance(60);
    j.check_released_once();
}

TEST_CASE("held button: the screens are built again (F5, a deploy) or the runtime stops while it is pressed - on_release runs")
{
    {
        Jog j;
        j.press();
        ui().rebuild_all();                                      // the widget is deleted
        j.button = nullptr;
        CHECK(j.cmd->get_number() == 0);
        CHECK(j.releases->get_number() == 1);
    }
    {
        Jog j;
        j.press();
        CHECK(ui().release_held("the runtime stops") == 1);      // (main: before the drivers stop)
        j.check_released_once();
        CHECK(ui().release_held("the runtime stops") == 0);
    }
}

TEST_CASE("held button: its popup is closed while it is pressed - on_release runs")
{
    Runtime rt;
    Tag* cmd = rt.tag("cmd", TagType::Bool, 0);
    Tag* releases = rt.tag("releases", TagType::Int, 0);
    REQUIRE(ui().build_screen(json::parse(kOther), "") != nullptr);
    REQUIRE(ui().build_screen(json::parse(R"json({ "name": "p", "popup": true, "w": 200, "h": 150, "children": [
        { "type": "button", "x": 20, "y": 20, "w": 120, "h": 60, "text": "JOG",
          "on_press": { "action": "set", "tag": "cmd", "value": true },
          "on_release": [ { "action": "set", "tag": "cmd", "value": false }, { "action": "inc", "tag": "releases" } ] } ] })json"), "") != nullptr);
    REQUIRE(ui().show_screen("o", "none"));
    REQUIRE(ui().open_popup("p"));
    rt.advance(50);
    lv_obj_t* button = nullptr;                                  // the only button on the top layer
    std::vector<lv_obj_t*> todo{ lv_layer_top() };
    while(!todo.empty() && !button) {
        lv_obj_t* o = todo.back();
        todo.pop_back();
        if(lv_obj_check_type(o, &lv_button_class)) button = o;
        for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) todo.push_back(lv_obj_get_child(o, static_cast<int32_t>(i)));
    }
    REQUIRE(button != nullptr);
    Finger f;
    f.on(button);
    rt.advance(100);
    REQUIRE(cmd->get_number() == 1);
    REQUIRE(ui().close_popup("p"));
    rt.advance(60);
    CHECK(cmd->get_number() == 0);
    CHECK(releases->get_number() == 1);
    f.pressed = false;
    rt.advance(100);
    CHECK(releases->get_number() == 1);
}

// ---------------------------------------------------------------- S1: the connection goes while the button is held

TEST_CASE("held button: the release made without a connection is kept, shown, and sent first when it is back")
{
    Jog j;
    Tag* sp = j.rt.tag("sp", TagType::Int, 0);
    Plc plc;
    plc->map(j.cmd);
    plc->map(sp);
    plc.up(j.rt);
    j.press();
    plc->answer();
    CHECK(plc.wire() == "cmd=1 ");

    plc->down();                                                 // the cable is pulled while the finger is down
    j.f.pressed = false;
    j.rt.advance(100);
    CHECK(j.cmd->get_number() == 0);
    CHECK(plc->queue.empty());
    CHECK(plc->kept_writes() == std::vector<std::string>{ "cmd" });
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Release waiting to be sent: cmd") != std::string::npos);

    // every other write made now is dropped, as before: an old command is not replayed later
    sp->set_number(55, nullptr);
    j.rt.pump();
    CHECK(plc->queue.empty());
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: sp (no connection)") != std::string::npos);

    // it is back (and read once - the PLC holds the ON): the OFF goes out before what is written next
    plc->report(j.cmd, 1);
    plc->connect();
    plc->read_once();
    sp->set_number(66, nullptr);
    j.rt.pump();
    REQUIRE(plc->queue.size() == 2);
    CHECK(plc->queue[0].tag == j.cmd);
    CHECK(plc->queue[0].value == 0);
    CHECK(plc->queue[1].tag == sp);
    plc->answer();
    CHECK(plc.wire() == "cmd=1 cmd=0 sp=66 ");
    CHECK(plc->kept_writes().empty());
    drivers().poll(millis());
    CHECK(plc->queue.empty());                                   // (sent once)
    write_watch_poll(millis() + kWriteNoticeMs + 1000);
    CHECK(write_watch_text().empty());
}

TEST_CASE("held button: a release that was in the queue when the connection went, or got no answer, is sent again")
{
    Jog j;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    j.press();
    plc->answer();
    j.f.pressed = false;
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);                             // the OFF waits in the queue ...
    plc->down();                                                 // ... and the connection goes: the queue is emptied
    CHECK(plc->kept_writes() == std::vector<std::string>{ "cmd" });
    plc->connect();
    drivers().poll(millis());
    CHECK(plc->queue.empty());                                   // (a round of reading first: review 5, Z6)
    plc->read_once();
    drivers().poll(millis());                                    // (the main loop, with no other write)
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].value == 0);

    plc->answer(FakePlc::WriteResult::NoAnswer);                 // a serial unit that was silent this once
    CHECK(plc->kept_writes() == std::vector<std::string>{ "cmd" });
    drivers().poll(millis());
    CHECK(plc->queue.empty());                                   // (not hammered: again after a second)
    drivers().poll(millis() + 1100);
    REQUIRE(plc->queue.size() == 1);
    plc->answer();
    CHECK(plc.wire() == "cmd=1 cmd=0 ");
    CHECK(plc->kept_writes().empty());
}

// ---------------------------------------------------------------- S3: the runtime stops

namespace {
class SlowPlc final : public Driver {
public:
    const char* type() const override { return "slow"; }
    bool start() override { return true; }
    void stop() override { stopped_with = left; }
    bool writes_waiting() override { if(left > 0) left--; return left > 0; }
    void up() { link_set(true); }
    void down() { link_set(false); }
    int left = 0, stopped_with = -1;
};
}

TEST_CASE("drivers: what waits to be written goes out before they stop - for a second at most")
{
    Runtime rt;
    DriverRegistry reg;
    auto p = std::make_unique<SlowPlc>();
    SlowPlc* d = p.get();
    d->up();
    reg.add(std::move(p));
    d->left = 5;
    CHECK(reg.flush_writes(1000));
    CHECK(d->left == 0);
    d->left = 1000000;                                           // a PLC that never takes it
    uint32_t t0 = millis();
    CHECK_FALSE(reg.flush_writes(60));
    CHECK(millis() - t0 < 500);
    d->down();                                                   // no connection: nothing to wait for
    t0 = millis();
    CHECK(reg.flush_writes(1000));
    CHECK(millis() - t0 < 100);
    d->up();
    d->left = 4;
    reg.stop_all();                                              // (stop_all waits by itself)
}

// ---------------------------------------------------------------- S7: a write of the value the tag holds already

TEST_CASE("tag: a write of the HMI side is passed to the drivers also when the value did not change; a value from the device is not")
{
    Runtime rt;
    Tag* t = rt.tag("run", TagType::Bool, 0);
    int driver = 0, other = 0;
    const int me = 0;
    t->subscribe(SubGroup::Driver, [&](Tag&, const Value&, const void* src) { if(src != &me) driver++; }, true);
    t->subscribe(SubGroup::Script, [&](Tag&, const Value&, const void*) { other++; });

    t->set_number(1, nullptr);
    rt.pump();
    CHECK(driver == 1);
    CHECK(other == 1);
    t->set_number(1, nullptr);                                   // "START" again: the PLC program cleared the bit meanwhile
    rt.pump();
    CHECK(driver == 2);
    CHECK(other == 1);                                           // (nothing changed for a script, an alarm, a log)
    rt.pump();
    CHECK(driver == 2);

    t->set_number_from_device(1, &me);                           // what the driver read: no echo
    rt.pump();
    CHECK(driver == 2);
    t->set_if_changed(Value::number(1), nullptr);                // a transfer that repeats every period
    rt.pump();
    CHECK(driver == 2);
    { TagEcho echo; t->set_number(1, nullptr); }                 // a widget that is brought up to date
    rt.pump();
    CHECK(driver == 2);

    // the value a device reports while the command waits is older than the command: it does not take its place
    t->set_number(1, nullptr);
    t->set_number_from_device(0, &me);
    rt.pump();
    CHECK(driver == 3);
    CHECK(t->get_number() == 1);
}

TEST_CASE("tag: a text field that shows a value from the device does not write it back")
{
    Runtime rt;
    Tag* t = rt.tag("name", "a");
    int driver = 0;
    const int me = 0;
    t->subscribe(SubGroup::Driver, [&](Tag&, const Value&, const void* src) { if(src != &me) driver++; }, true);
    REQUIRE(ui().build_screen(json::parse(R"json({ "name": "s", "children": [
        { "type": "textarea", "x": 10, "y": 10, "w": 200, "h": 40, "bind": { "text": "name" } } ] })json"), "") != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    t->set_from_device(Value::string("b"), &me);
    rt.advance(50);
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    CHECK(driver == 0);
}

// ---------------------------------------------------------------- S10: writes at the start

TEST_CASE("drivers: what is written before the device was read for the first time is not sent - however fast the PLC answers")
{
    for(const bool fast : { true, false }) {
        CAPTURE(fast);
        Runtime rt;                                              // (a fresh tag store: the main loop has not run)
        Tag* sp = rt.tag("sp", TagType::Int, 0);
        Tag* cmd = rt.tag("cmd", TagType::Bool, 0);
        Plc plc;
        plc->map(sp);
        plc->map(cmd);
        std::vector<std::string> said;
        static std::vector<std::string>* s_said;
        s_said = &said;
        set_log_sink([](LogLevel, const std::string& m) { if(m.find("before the device was read") != std::string::npos) s_said->push_back(m); });
        if(fast) { plc->connect(); plc->read_once(); }           // the PLC answered before the first pass of the main loop
        sp->set_number(77, nullptr);                             // a start script, --set
        rt.pump();                                               // pass 1
        if(!fast) plc->connect();
        cmd->set_number(1, nullptr);                             // a schedule that catches up, in the first pass
        rt.pump();                                               // pass 2
        if(!fast) plc->read_once();
        CHECK(plc->queue.empty());
        if(fast) CHECK(said.size() == 1);                        // (one line, not one for each tag)
        set_log_sink(nullptr);
        rt.pump();
        CHECK(plc->queue.empty());                               // (nothing was kept for later)
        sp->set_number(78, nullptr);                             // the operator
        rt.pump();
        REQUIRE(plc->queue.size() == 1);
        CHECK(plc->queue[0].value == 78);
        plc->answer();
    }
}

// ---------------------------------------------------------------- S14: a write that does not arrive is said on the screen

TEST_CASE("a button for a device that is not connected: the press is refused on the screen, the tag keeps its value")
{
    Runtime rt;
    Tag* run = rt.tag("run", TagType::Bool, 0);
    Tag* local = rt.tag("local", TagType::Bool, 0);
    Plc plc;
    plc->map(run);                                               // (down)
    REQUIRE(ui().build_screen(json::parse(R"json({ "name": "s", "children": [
        { "type": "button", "x": 20, "y": 20, "w": 120, "h": 60, "text": "START",
          "on_click": [ { "action": "set", "tag": "run", "value": true }, { "action": "set", "tag": "local", "value": true } ] } ] })json"), "") != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    Finger f;
    f.point = { 80, 50 }; f.pressed = true; rt.advance(60);
    f.pressed = false; rt.advance(60);
    CHECK(run->get_number() == 0);                               // (it showed 1, as if the PLC had it)
    CHECK(local->get_number() == 1);                             // the rest of the actions ran
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: run (no connection)") != std::string::npos);
    // the badge is a line of the sign on the top layer (badge.hpp), under the one of the connection
    bool found = false;
    for(uint32_t i = 0; badge_lines() && i < lv_obj_get_child_count(badge_lines()); i++)
        if(std::string(lv_label_get_text(lv_obj_get_child(badge_lines(), static_cast<int32_t>(i)))).find("Not sent") != std::string::npos) found = true;
    CHECK(found);
    write_watch_poll(millis() + kWriteNoticeMs + 1000);          // it goes by itself
    CHECK(write_watch_text().empty());

    // connected: written, nothing is said
    plc.up(rt);
    f.pressed = true; rt.advance(60);
    f.pressed = false; rt.advance(60);
    CHECK(run->get_number() == 1);
    REQUIRE(plc->queue.size() == 1);
    write_watch_poll(millis());
    CHECK(write_watch_text().empty());

    // the PLC refuses it (a Modbus exception, an end code): said too
    plc->answer(FakePlc::WriteResult::Refused);
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: run (refused by the device)") != std::string::npos);
}

TEST_CASE("the texts of the badge for a write that was not sent are translated")
{
    for(const char* lang : { "ja", "de", "zh" }) {
        CAPTURE(lang);
        set_system_language(lang);
        for(const char* en : { "Release waiting to be sent", "Not sent", "no connection", "refused by the device", "no answer", "not in write_ranges", "does not fit the address", "too many writes waiting" }) {
            CAPTURE(en);
            CHECK(sys_text_known(en, lang));
        }
    }
    set_system_language("en");
}

// ================================================================ review 5, SAF3: a release the device refuses

namespace {
std::mutex g_held_log_mutex;
std::vector<std::string> g_held_log;
struct HeldLog {
    HeldLog() { { std::lock_guard<std::mutex> l(g_held_log_mutex); g_held_log.clear(); }
                set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_held_log_mutex); g_held_log.push_back(m); }); }
    ~HeldLog() { set_log_sink(nullptr); }
    int count(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_held_log_mutex);
        int n = 0;
        for(const std::string& m : g_held_log) if(m.find(part) != std::string::npos) n++;
        return n;
    }
};
}

TEST_CASE("held button: a release the device refuses stays kept and shown, is asked again at a slowing pace, and three lines are all the log gets")
{
    Jog j;
    HeldLog log;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    j.press();
    plc->answer();
    j.f.pressed = false;
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);                             // the OFF ...
    plc->answer(FakePlc::WriteResult::Refused);                  // ... and the PLC says no (Modbus exception 06 "busy", an end code)
    // (it was dropped: "asking again changes nothing" - and the PLC kept the ON)
    CHECK(plc->kept_writes() == std::vector<std::string>{ "cmd" });
    CHECK(plc->kept_refused() == std::vector<std::string>{ "cmd" });
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Release waiting to be sent: cmd (refused by the device)") != std::string::npos);
    CHECK(write_watch_text().find("Not sent") == std::string::npos);
    CHECK(log.count("the device refused 'cmd' = 0, the release of a held button: it is kept and asked again") == 1);

    // asked again after 1, 2, 4, 8, 16 s, then every 30 s - not sooner, and for as long as it is refused
    int asked = 0;
    for(uint32_t wait : { 1000u, 2000u, 4000u, 8000u, 16000u, 30000u, 30000u, 30000u }) {
        CAPTURE(wait);
        CHECK(Driver::refused_pace_ms(static_cast<uint32_t>(asked + 1)) == wait);
        drivers().poll(millis() + wait - 300);
        CHECK(plc->queue.empty());
        drivers().poll(millis() + wait + 100);
        REQUIRE(plc->queue.size() == 1);
        CHECK(plc->queue[0].tag == j.cmd);
        CHECK(plc->queue[0].value == 0);
        asked++;
        write_watch_poll(millis());                              // (on the wire: the sign does not go and come)
        CHECK(write_watch_text().find("Release waiting to be sent: cmd (refused by the device)") != std::string::npos);
        plc->answer(FakePlc::WriteResult::Refused);
        CHECK(plc->kept_writes() == std::vector<std::string>{ "cmd" });
    }
    // an address the PLC does not have is refused for ever: the log is not flooded
    CHECK(log.count("the device refused 'cmd'") == 1);
    CHECK(log.count("the device still refuses 'cmd' = 0 (6 times") == 1);
    CHECK(log.count("still refuses") == 1);
    CHECK(log.count("kept from when it could not be sent, is sent now") == 0);

    // the PLC takes it at last
    drivers().poll(millis() + 30100);
    REQUIRE(plc->queue.size() == 1);
    plc->answer();
    CHECK(plc.wire() == "cmd=1 cmd=0 ");
    CHECK(plc->kept_writes().empty());
    CHECK(plc->kept_refused().empty());
    CHECK(log.count("the device took 'cmd' = 0 now, after it had refused it 9 time(s)") == 1);
    drivers().poll(millis() + 120000);
    CHECK(plc->queue.empty());                                   // (once)
    write_watch_poll(millis());
    CHECK(write_watch_text().empty());
}

TEST_CASE("held button: a refused release that waits gives way to a newer write of its tag - it is not sent after it")
{
    Jog j;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    j.press();
    plc->answer();
    j.f.pressed = false;
    j.rt.advance(100);
    plc->answer(FakePlc::WriteResult::Refused);
    REQUIRE(plc->kept_refused() == std::vector<std::string>{ "cmd" });

    // the button is pressed again before the OFF was taken: the ON is the newest wish now
    REQUIRE(ui().show_screen("s", "none"));                      // (its on_release went to the other screen)
    j.rt.advance(50);
    j.f.on(j.button);
    j.rt.advance(100);
    REQUIRE(j.cmd->get_number() == 1);
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].value == 1);
    CHECK(plc->kept_writes().empty());
    plc->answer();
    drivers().poll(millis() + 60000);                            // (the OFF asked again now switched the held button off in the PLC)
    CHECK(plc->queue.empty());
    CHECK(plc.wire() == "cmd=1 cmd=1 ");

    // its own release is a new wish: refused, it starts at a second again
    j.f.pressed = false;
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);
    plc->answer(FakePlc::WriteResult::Refused);
    drivers().poll(millis() + 1100);
    REQUIRE(plc->queue.size() == 1);
    plc->answer();
    CHECK(plc.wire() == "cmd=1 cmd=1 cmd=0 ");
    CHECK(plc->kept_writes().empty());
}

// ================================================================ review 5, Q1: a refused release ends when the device holds its value

namespace {
// the jog button was pressed (the PLC took the ON), released, and the PLC refused the OFF
struct RefusedRelease {
    Jog j;
    HeldLog log;
    Plc plc;
    explicit RefusedRelease(bool rounds = true)
    {
        plc->rounds = rounds;
        plc->map(j.cmd);
        plc.up(j.rt);
        plc->report(j.cmd, 0);
        j.press();
        plc->answer();
        plc->report(j.cmd, 1);                                   // (read back: the PLC holds the ON)
        plc->read_once();
        j.f.pressed = false;
        j.rt.advance(100);
        REQUIRE(plc->queue.size() == 1);
        plc->answer(FakePlc::WriteResult::Refused);
        REQUIRE(plc->kept_refused() == std::vector<std::string>{ "cmd" });
    }
    bool waiting() { return plc->kept_writes() == std::vector<std::string>{ "cmd" }; }
    // nothing is asked again, however long it takes
    void check_over()
    {
        CHECK(plc->kept_writes().empty());
        CHECK(plc->kept_refused().empty());
        for(uint32_t ms : { 1100u, 3000u, 40000u, 400000u }) { drivers().poll(millis() + ms); CHECK(plc->queue.empty()); }
        write_watch_poll(millis());
        CHECK(write_watch_text().find("Release waiting") == std::string::npos);
        CHECK(log.count("the device holds that value now") == 1);
    }
};
}

TEST_CASE("held button: a refused release is over when the device is read at its value - what another station sets later is not undone")
{
    RefusedRelease r;
    // the PLC program resets the bit by itself; the round after the one that ran at the refusal reads it
    r.plc->read_once();
    drivers().poll(millis());
    CHECK(r.waiting());                                          // (nothing was read yet)
    r.plc->report(r.j.cmd, 0);
    drivers().poll(millis());
    r.check_over();
    // another station switches it on, seconds later (the stale OFF of this HMI landed on it at the next asking)
    r.plc->report(r.j.cmd, 1);
    r.plc->read_once();
    r.j.rt.advance(50);
    r.check_over();
    CHECK(r.plc.wire() == "cmd=1 ");
    CHECK(r.j.cmd->get_number() == 1);                           // (shown as the PLC holds it)
}

TEST_CASE("held button: a read that was on its way when the release was refused does not end it")
{
    RefusedRelease r;
    // the round that runs at the refusal: its read of the bit may be from before the press
    r.plc->report(r.j.cmd, 0);
    drivers().poll(millis());
    CHECK(r.waiting());
    r.plc->read_once();                                          // that round is over
    drivers().poll(millis());
    CHECK(r.waiting());
    // the next round reads the ON the PLC holds: asked again, as before
    r.plc->report(r.j.cmd, 1);
    drivers().poll(millis());
    CHECK(r.waiting());
    drivers().poll(millis() + 1100);
    REQUIRE(r.plc->queue.size() == 1);
    // (while it is on the wire nothing is decided: its answer comes first)
    r.plc->report(r.j.cmd, 0);
    drivers().poll(millis());
    CHECK(r.waiting());
    r.plc->answer(FakePlc::WriteResult::Refused);
    CHECK(r.waiting());
    r.plc->report(r.j.cmd, 1);
    drivers().poll(millis());
    CHECK(r.waiting());
    // ... until a read gives the OFF
    r.plc->report(r.j.cmd, 0);
    drivers().poll(millis());
    r.check_over();
    CHECK(r.plc.wire() == "cmd=1 ");
}

TEST_CASE("held button: a refused release of a driver that gets changes sent ends by a report made after the refusal")
{
    RefusedRelease r(false);
    // a change sampled before the refusal arrives after it: not believed at once ...
    r.plc->report(r.j.cmd, 0);
    drivers().poll(millis() + 500);
    CHECK(r.waiting());
    r.plc->report(r.j.cmd, 1);                                   // ... and the newer one says the PLC holds the ON
    drivers().poll(millis() + 2100);
    CHECK(r.waiting());
    REQUIRE(r.plc->queue.size() == 1);                           // (asked again meanwhile)
    r.plc->answer(FakePlc::WriteResult::Refused);
    // from then on a report counts as it comes
    r.plc->report(r.j.cmd, 0);
    drivers().poll(millis() + 2200);
    r.check_over();
}

TEST_CASE("held button: a refused release of a row that is never read (\"access\": \"wo\") is not kept - said once, as 0.9.1 did not send it again (review 5, Z5)")
{
    Jog j;
    HeldLog log;
    Plc plc;
    plc->map_write_only(j.cmd);
    plc.up(j.rt);
    j.press();
    plc->answer();
    j.f.pressed = false;
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);
    plc->answer(FakePlc::WriteResult::Refused);
    // (it was asked again for ever: the OFF landed on the ON another station had written meanwhile)
    CHECK(plc->kept_writes().empty());
    CHECK(plc->kept_refused().empty());
    for(uint32_t ms : { 1100u, 3000u, 40000u, 400000u }) { plc->read_once(); drivers().poll(millis() + ms); CHECK(plc->queue.empty()); }
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: cmd (refused by the device)") != std::string::npos);
    CHECK(write_watch_text().find("Release waiting") == std::string::npos);
    CHECK(log.count("the device refused 'cmd' = 0, the release of a held button. The address it is written to is not read back") == 1);
    CHECK(plc.wire() == "cmd=1 ");
    write_watch_reset();
}

// ================================================================ review 5, Z6: a release kept while the PLC was away

namespace {
// the jog button was pressed (the PLC took the ON and was read at it), the connection went, the finger was lifted
struct AwayRelease {
    Jog j;
    HeldLog log;
    Plc plc;
    explicit AwayRelease(bool write_only = false, bool rounds = true)
    {
        plc->rounds = rounds;
        if(write_only) plc->map_write_only(j.cmd);
        else plc->map(j.cmd);
        plc.up(j.rt);
        j.press();
        plc->answer();
        if(!write_only) { plc->report(j.cmd, 1); plc->read_once(); }
        plc->down();
        j.f.pressed = false;
        j.rt.advance(100);
        REQUIRE(plc->kept_writes() == std::vector<std::string>{ "cmd" });
    }
};
}

TEST_CASE("held button: a release kept while the PLC was away is sent when it is back only after a read - not when the PLC holds the OFF already (review 5, Z6)")
{
    SUBCASE("the PLC was read at OFF (its program, another station): over, not sent") {
        AwayRelease a;
        a.plc->connect();
        drivers().poll(millis());
        CHECK(a.plc->queue.empty());                             // (not before the first round)
        a.plc->report(a.j.cmd, 0);
        a.plc->read_once();
        drivers().poll(millis());
        CHECK(a.plc->queue.empty());
        CHECK(a.plc->kept_writes().empty());
        for(uint32_t ms : { 1100u, 40000u }) { drivers().poll(millis() + ms); CHECK(a.plc->queue.empty()); }
        CHECK(a.log.count("holds that value already") == 1);
        // another station switches it on later: not undone
        a.plc->report(a.j.cmd, 1);
        a.plc->read_once();
        drivers().poll(millis() + 60000);
        CHECK(a.plc->queue.empty());
        CHECK(a.plc.wire() == "cmd=1 ");
    }
    SUBCASE("the PLC was read at ON: the OFF is sent, before what is written next") {
        AwayRelease a;
        a.plc->connect();
        a.plc->report(a.j.cmd, 1);
        a.plc->read_once();
        drivers().poll(millis());
        REQUIRE(a.plc->queue.size() == 1);
        CHECK(a.plc->queue[0].value == 0);
        a.plc->answer();
        CHECK(a.plc->kept_writes().empty());
        CHECK(a.plc.wire() == "cmd=1 cmd=0 ");
    }
    SUBCASE("a round without a report of the tag (refused, not read): sent, as before") {
        AwayRelease a;
        a.plc->connect();
        a.plc->read_once();
        drivers().poll(millis());
        REQUIRE(a.plc->queue.size() == 1);
        CHECK(a.plc->queue[0].value == 0);
    }
    SUBCASE("the button is pressed again before the round: the new press is the wish, the old OFF is not sent after it") {
        AwayRelease a;
        a.plc->connect();
        for(int i = 0; i < 3; i++) a.j.rt.pump();
        REQUIRE(ui().show_screen("s", "none"));
        a.j.rt.advance(50);
        a.j.f.on(a.j.button);
        a.j.rt.advance(100);
        REQUIRE(a.plc->queue.size() == 1);
        CHECK(a.plc->queue[0].value == 1);
        a.plc->answer();
        CHECK(a.plc->kept_writes().empty());
        a.plc->read_once();
        drivers().poll(millis() + 60000);
        CHECK(a.plc->queue.empty());
    }
    SUBCASE("the connection goes again before the round: still waiting, and read first when it is back") {
        AwayRelease a;
        a.plc->connect();
        a.plc->down();
        a.plc->connect();
        drivers().poll(millis());
        CHECK(a.plc->queue.empty());
        a.plc->report(a.j.cmd, 0);
        a.plc->read_once();
        drivers().poll(millis());
        CHECK(a.plc->queue.empty());
        CHECK(a.plc->kept_writes().empty());
    }
    SUBCASE("a row that is never read: sent at once, as 0.9.1 did") {
        AwayRelease a(true);
        a.plc->connect();
        drivers().poll(millis());
        REQUIRE(a.plc->queue.size() == 1);
        CHECK(a.plc->queue[0].value == 0);
    }
    SUBCASE("a driver that gets changes sent (opcua_client): sent at once, as 0.9.1 did") {
        AwayRelease a(false, false);
        a.plc->connect();
        drivers().poll(millis());
        REQUIRE(a.plc->queue.size() == 1);
        CHECK(a.plc->queue[0].value == 0);
    }
    write_watch_reset();
}

TEST_CASE("drivers: a row \"access\": \"wo\" of a PLC driver is a tag the driver does not read back; one read by another row of the map is")
{
    Runtime rt;
    Tag* a = rt.tag("a", TagType::Bool, 0);
    Tag* b = rt.tag("b", TagType::Bool, 0);
    DriverRegistry reg;
    FakePlc* made = nullptr;
    reg.register_type("slmp", [&](const json&) { auto p = std::make_unique<FakePlc>(); made = p.get(); return p; });
    json cfg = json::parse(R"([ { "type": "slmp", "name": "plc", "map": [ { "tag": "a", "access": "wo" }, { "tag": "b", "access": "WO" }, { "tag": "b", "access": "rw" } ] } ])");
    REQUIRE(reg.load(&cfg) == 1);
    made->map(a);
    made->map(b);
    // (seen from what becomes of a refused release: a write-only one is not kept)
    made->connect();
    made->read_once();
    for(int i = 0; i < 3; i++) rt.pump();
    a->set_number(1, nullptr); b->set_number(1, nullptr);
    rt.pump();
    made->answer();
    { MustArrive release; a->set_number(0, nullptr); b->set_number(0, nullptr); }
    rt.pump();
    made->answer(FakePlc::WriteResult::Refused);
    CHECK(made->kept_refused() == std::vector<std::string>{ "b" });
    made->down();
    reg.stop_all();
    write_watch_reset();
}

// ================================================================ review 5, Y10: a kept release is judged by a read of its own address

namespace {
// a driver of `type` loaded with the rows of `rows` (DriverRegistry::load: what it reads back is from the map); the tag
// "cmd" was written ON, and read back at ON from whatever the map reads for it
struct MappedCmd {
    Runtime rt;
    Tag* cmd;
    HeldLog log;
    DriverRegistry reg;
    FakePlc* made = nullptr;
    MappedCmd(const char* type, const char* rows, TagType tt = TagType::Bool, double on = 1)
    {
        cmd = rt.tag("cmd", tt, 0);
        rt.tag("permit", TagType::Bool, 0);
        reg.register_type(type, [&](const json&) { auto p = std::make_unique<FakePlc>(); made = p.get(); return p; });
        json cfg = json::array({ json{ { "type", type }, { "name", "plc" }, { "map", json::parse(rows) } } });
        REQUIRE(reg.load(&cfg) == 1);
        made->map(cmd);
        made->connect();
        made->read_once();
        for(int i = 0; i < 3; i++) rt.pump();
        cmd->set_number(on, nullptr);
        rt.pump();
        REQUIRE(made->queue.size() == 1);
        made->answer();
        made->report(cmd, on);
        made->read_once();
    }
    ~MappedCmd() { made->down(); reg.stop_all(); write_watch_reset(); }
    void release(double off) { { MustArrive r; cmd->set_number(off, nullptr); } rt.pump(); }
    // the connection went, the release was made, the connection is back and a round read `off` for the tag (a feedback
    // input of the PLC that stopped the drive): true = the release was sent
    bool sent_after_reconnect(double off)
    {
        made->down();
        release(off);
        REQUIRE(made->kept_writes() == std::vector<std::string>{ "cmd" });
        made->connect();
        made->report(cmd, off);
        made->read_once();
        made->poll_writes(millis());
        if(made->queue.empty()) {
            CHECK(made->kept_writes().empty());
            CHECK(log.count("holds that value already") == 1);
            return false;
        }
        REQUIRE(made->queue.size() == 1);
        CHECK(made->queue[0].value == doctest::Approx(off));
        made->answer();
        CHECK(made->kept_writes().empty());
        return true;
    }
    // the device refused the release: true = it is kept (and ends when a read gives its value), false = not kept, said once
    bool kept_when_refused(double off)
    {
        release(off);
        REQUIRE(made->queue.size() == 1);
        made->answer(FakePlc::WriteResult::Refused);
        if(made->kept_refused().empty()) {
            CHECK(made->kept_writes().empty());
            CHECK(log.count("The address it is written to is not read back") == 1);
            for(uint32_t ms : { 1100u, 40000u }) { made->read_once(); made->poll_writes(millis() + ms); CHECK(made->queue.empty()); }
            return false;
        }
        CHECK(made->kept_refused() == std::vector<std::string>{ "cmd" });
        made->read_once();                                       // (the round that ran at the refusal is over)
        made->poll_writes(millis());
        CHECK(made->kept_refused() == std::vector<std::string>{ "cmd" });
        made->report(cmd, off);
        made->poll_writes(millis());
        CHECK(made->kept_writes().empty());
        CHECK(log.count("the device holds that value now") == 1);
        return true;
    }
};
}

TEST_CASE("held button: a command row with a feedback read at another address - the release is sent when the link is back, as 0.9.1 did (review 5, Y10)")
{
    // jog: the command coil is written, a discrete input says whether the drive runs. The PLC stopped the drive when the
    // link dropped: the feedback reads OFF, the command coil is still ON - the OFF must go out
    const char* rows = R"([ { "tag": "cmd", "area": "coil", "addr": 100, "access": "wo" }, { "tag": "cmd", "area": "discrete", "addr": 100 } ])";
    SUBCASE("kept for no connection: sent") { MappedCmd m("modbus_tcp", rows); CHECK(m.sent_after_reconnect(0)); CHECK(m.made->wire.size() == 2); }
    SUBCASE("refused by the device: not kept, said once") { MappedCmd m("modbus_tcp", rows); CHECK_FALSE(m.kept_when_refused(0)); }
    SUBCASE("the same address of another unit is another address") {
        const char* unit = R"([ { "tag": "cmd", "area": "coil", "addr": 100, "access": "wo", "unit_id": 2 }, { "tag": "cmd", "area": "coil", "addr": 100, "access": "ro" } ])";
        MappedCmd m("modbus_tcp", unit);
        CHECK(m.sent_after_reconnect(0));
    }
    SUBCASE("a command row that is read too (\"rw\"), plus the feedback: the tag's value may be the feedback's - sent / not kept") {
        const char* rw = R"([ { "tag": "cmd", "area": "coil", "addr": 100 }, { "tag": "cmd", "area": "discrete", "addr": 100 } ])";
        { MappedCmd m("modbus_tcp", rw); CHECK(m.sent_after_reconnect(0)); }
        { MappedCmd m("modbus_tcp", rw); CHECK_FALSE(m.kept_when_refused(0)); }
    }
    SUBCASE("a read of the same address for another tag does not count") {
        const char* other = R"([ { "tag": "cmd", "area": "coil", "addr": 100, "access": "wo" }, { "tag": "permit", "area": "coil", "addr": 100, "access": "ro" } ])";
        MappedCmd m("modbus_tcp", other);
        CHECK(m.sent_after_reconnect(0));
    }
}

TEST_CASE("held button: a command row that is also read, and read nowhere else - its read-back still ends the kept release (review 5, Y10)")
{
    SUBCASE("one row, read and written: refused, kept until read at OFF") {
        MappedCmd m("modbus_tcp", R"([ { "tag": "cmd", "area": "coil", "addr": 100, "access": "rw" } ])");
        CHECK(m.kept_when_refused(0));
    }
    SUBCASE("a write-only row and a read-only row of the same address (written alike but for case and spaces)") {
        const char* rows = R"([ { "tag": "cmd", "area": "coil", "addr": 100, "access": "wo" }, { "tag": "cmd", "area": " Coil ", "addr": 100, "access": "ro" } ])";
        { MappedCmd m("modbus_tcp", rows); CHECK_FALSE(m.sent_after_reconnect(0)); }
        { MappedCmd m("modbus_tcp", rows); CHECK(m.kept_when_refused(0)); }
    }
}

TEST_CASE("held button: a bit of a word - only a read of the same bit judges the kept release (review 5, Y10)")
{
    SUBCASE("written DB1.DBX0.3, read DB1.DBX0.4: sent / not kept") {
        const char* rows = R"([ { "tag": "cmd", "addr": "DB1.DBX0.3", "access": "wo" }, { "tag": "cmd", "addr": "DB1.DBX0.4", "access": "ro" } ])";
        { MappedCmd m("s7", rows); CHECK(m.sent_after_reconnect(0)); }
        { MappedCmd m("s7", rows); CHECK_FALSE(m.kept_when_refused(0)); }
    }
    SUBCASE("written DB1.DBX0.3, its word DB1.DBW0 read: another address") {
        MappedCmd m("s7", R"([ { "tag": "cmd", "addr": "DB1.DBX0.3", "access": "wo" }, { "tag": "cmd", "addr": "DB1.DBW0", "access": "ro" } ])");
        CHECK(m.sent_after_reconnect(0));
    }
    SUBCASE("written and read DB1.DBX0.3: judged by the read") {
        const char* rows = R"([ { "tag": "cmd", "addr": "DB1.DBX0.3", "access": "wo" }, { "tag": "cmd", "addr": "db1.dbx0.3", "access": "ro" } ])";
        { MappedCmd m("s7", rows); CHECK_FALSE(m.sent_after_reconnect(0)); }
        { MappedCmd m("s7", rows); CHECK(m.kept_when_refused(0)); }
    }
}

TEST_CASE("held button: scaled rows - the kept release is judged only by a read of the same address with the same scale (review 5, Y10)")
{
    SUBCASE("written and read holding 10, scale 0.1: judged by the read") {
        const char* rows = R"([ { "tag": "cmd", "area": "holding", "addr": 10, "scale": 0.1, "access": "wo" }, { "tag": "cmd", "area": "holding", "addr": 10, "scale": 0.1, "access": "ro" } ])";
        { MappedCmd m("modbus_tcp", rows, TagType::Float, 7.3); CHECK_FALSE(m.sent_after_reconnect(0.5)); }
        { MappedCmd m("modbus_tcp", rows, TagType::Float, 7.3); CHECK(m.kept_when_refused(0.5)); }
    }
    SUBCASE("written holding 10, read input 10 (scaled alike): sent / not kept") {
        const char* rows = R"([ { "tag": "cmd", "area": "holding", "addr": 10, "scale": 0.1, "access": "wo" }, { "tag": "cmd", "area": "input", "addr": 10, "scale": 0.1 } ])";
        { MappedCmd m("modbus_tcp", rows, TagType::Float, 7.3); CHECK(m.sent_after_reconnect(0.5)); }
        { MappedCmd m("modbus_tcp", rows, TagType::Float, 7.3); CHECK_FALSE(m.kept_when_refused(0.5)); }
    }
    SUBCASE("the same register read with another offset: what it reads is not what was written - sent") {
        const char* rows = R"([ { "tag": "cmd", "area": "holding", "addr": 10, "offset": 5, "access": "wo" }, { "tag": "cmd", "area": "holding", "addr": 10, "access": "ro" } ])";
        MappedCmd m("modbus_tcp", rows, TagType::Float, 7.3);
        CHECK(m.sent_after_reconnect(0.5));
    }
}

TEST_CASE("held button: a refused release of a scaled number ends at the value as the tag holds it")
{
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Float, 0);
    Plc plc;
    plc->map(sp);
    plc.up(rt);
    sp->set_number(7.3, nullptr);
    rt.pump();
    plc->answer();
    { MustArrive release; sp->set_number(0.1, nullptr); }
    rt.pump();
    plc->answer(FakePlc::WriteResult::Refused);
    REQUIRE(plc->kept_refused() == std::vector<std::string>{ "sp" });
    plc->read_once();
    drivers().poll(millis());
    plc->report(sp, 0.2);
    drivers().poll(millis());
    CHECK(plc->kept_refused() == std::vector<std::string>{ "sp" });
    plc->report(sp, static_cast<double>(0.1f));                  // (a float32 of the PLC: 0.100000001490116)
    drivers().poll(millis());
    CHECK(plc->kept_writes().empty());
}

TEST_CASE("held button: no release is kept for a press that the device did not take")
{
    Jog j;
    HeldLog log;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    auto again = [&] { REQUIRE(ui().show_screen("s", "none")); j.rt.advance(50); j.f.on(j.button); j.rt.advance(100); };
    auto lift = [&] { j.f.pressed = false; j.rt.advance(100); };
    auto nothing_kept = [&] {
        CHECK(plc->kept_writes().empty());
        for(uint32_t ms : { 1100u, 40000u }) { drivers().poll(millis() + ms); CHECK(plc->queue.empty()); }
        write_watch_poll(millis());
        CHECK(write_watch_text().find("Release waiting") == std::string::npos);
    };

    SUBCASE("the device refused the press") {
        j.press();
        plc->answer(FakePlc::WriteResult::Refused);              // (an address that may not be written, "busy")
        lift();
        REQUIRE(plc->queue.size() == 1);                         // written once, as any other value ...
        CHECK(plc->queue[0].value == 0);
        plc->answer(FakePlc::WriteResult::Refused);
        nothing_kept();                                          // ... and not asked again (it was, for ever)
        write_watch_poll(millis());
        CHECK(write_watch_text().find("Not sent: cmd (refused by the device)") != std::string::npos);
        CHECK(plc.wire().empty());
    }
    SUBCASE("the device refused the press, and the answer came after the finger was up") {
        j.press();
        lift();
        REQUIRE(plc->queue.size() == 2);                         // the ON and the OFF wait together
        plc->answer(FakePlc::WriteResult::Refused);
        nothing_kept();
        CHECK(log.count("it had refused the press too") == 1);
    }
    SUBCASE("the press was waiting when the connection went") {
        j.press();
        lift();
        REQUIRE(plc->queue.size() == 2);
        plc->drop();
        plc->down();
        plc->connect();
        nothing_kept();
        CHECK(plc.wire().empty());
    }
    SUBCASE("the press did not fit the address") {
        j.press();
        plc->misfit();
        lift();
        plc->answer(FakePlc::WriteResult::Refused);
        nothing_kept();
    }
    SUBCASE("the press was refused on the screen (no connection), and the device is back at the release") {
        plc->down();
        j.f.on(j.button);
        j.rt.advance(100);
        CHECK(j.cmd->get_number() == 0);
        plc->connect();
        lift();
        REQUIRE(plc->queue.size() == 1);
        plc->answer(FakePlc::WriteResult::Refused);
        nothing_kept();
    }
    SUBCASE("a press that got no answer may have been taken: its release is kept") {
        j.press();
        plc->answer(FakePlc::WriteResult::NoAnswer);
        lift();
        plc->answer(FakePlc::WriteResult::Refused);
        CHECK(plc->kept_refused() == std::vector<std::string>{ "cmd" });
    }
    SUBCASE("a press that was taken after one that was refused: its release is kept") {
        j.press();
        plc->answer(FakePlc::WriteResult::Refused);
        lift();
        plc->answer();
        again();
        lift();                                                  // (before the answer to the press: what becomes of it is open)
        REQUIRE(plc->queue.size() == 2);
        plc->answer(FakePlc::WriteResult::Sent);
        CHECK(plc->kept_writes().empty());
        again();
        plc->answer();
        lift();
        plc->answer(FakePlc::WriteResult::Refused);
        CHECK(plc->kept_refused() == std::vector<std::string>{ "cmd" });
    }
    write_watch_reset();
}

// ================================================================ review 5, SAF4: the drivers are started again

TEST_CASE("drivers started again (System > Driver Apply): a release that waits for its PLC goes to the new driver of the tag, and is sent first")
{
    Runtime rt;
    HeldLog log;
    Tag* cmd = rt.tag("cmd", TagType::Bool, 1);
    Tag* gone = rt.tag("gone", TagType::Bool, 1);
    DriverRegistry reg;
    FakePlc* made = nullptr;
    reg.register_type("fake", [&](const json&) { auto p = std::make_unique<FakePlc>(); made = p.get(); return p; });
    json cfg = json::parse(R"([ { "type": "fake", "name": "plc" } ])");
    auto up = [&] { made->connect(); made->read_once(); for(int i = 0; i < 3; i++) rt.pump(); };
    REQUIRE(reg.load(&cfg) == 1);
    FakePlc* first = made;
    first->map(cmd);
    first->map(gone);
    up();
    first->down();                                               // the PLC is away ...
    { MustArrive release; cmd->set_number(0, nullptr); gone->set_number(0, nullptr); }     // ... when the button is let go
    rt.pump();
    REQUIRE(first->kept_writes() == std::vector<std::string>{ "cmd", "gone" });

    reg.stop_all(true);                                          // "Apply": the drivers stop ...
    made = nullptr;
    REQUIRE(reg.load(&cfg) == 1);                                // ... and new ones start
    REQUIRE(made != nullptr);
    made->map(cmd);                                              // ("gone" is not this driver's any more)
    made->down();
    gone->set_device_driver("");
    CHECK(reg.adopt_kept() == 1);
    // (the kept OFF went with the old driver: the badge was gone, and the PLC kept the ON after it was back)
    CHECK(made->kept_writes() == std::vector<std::string>{ "cmd" });
    CHECK(log.count("'gone' = false, the release of a held button, was waiting to be sent: no driver has that tag any more - not sent") == 1);
    bool said = false;
    for(const WriteNotice& n : write_notices(millis(), 60000)) said = said || n.tag == "gone";
    CHECK(said);
    CHECK(reg.adopt_kept() == 0);                                // (handed on once)

    up();                                                        // the PLC is back
    reg.poll(millis());
    REQUIRE(made->queue.size() == 1);
    CHECK(made->queue[0].tag == cmd);
    CHECK(made->queue[0].value == 0);
    made->answer();
    CHECK(made->kept_writes().empty());
    reg.poll(millis() + 60000);
    CHECK(made->queue.empty());

    // one that waits because the PLC refuses it is handed on too, and asked at once by the new driver
    cmd->set_number(1, nullptr);
    rt.pump();
    made->answer();
    { MustArrive release; cmd->set_number(0, nullptr); }
    rt.pump();
    made->answer(FakePlc::WriteResult::Refused);
    REQUIRE(made->kept_refused() == std::vector<std::string>{ "cmd" });
    made->down();
    reg.stop_all(true);
    REQUIRE(reg.load(&cfg) == 1);
    made->map(cmd);
    CHECK(reg.adopt_kept() == 1);
    up();
    reg.poll(millis());
    REQUIRE(made->queue.size() == 1);
    CHECK(made->queue[0].value == 0);
    made->answer();

    // the runtime ends (nothing comes after): what could not be sent is said, and is not waiting for a next time
    { MustArrive release; cmd->set_number(0, nullptr); }
    rt.pump();
    made->answer(FakePlc::WriteResult::Refused);
    made->down();
    reg.stop_all();
    CHECK(log.count("'cmd' = false, the release of a held button, was still waiting to be sent when the driver stopped - not sent") == 1);
    REQUIRE(reg.load(&cfg) == 1);
    CHECK(reg.adopt_kept() == 0);
    made->down();
    reg.stop_all();
    write_watch_reset();
}

TEST_CASE("Project::restart_drivers hands the kept releases to the new drivers")
{
    // (the wiring of the test above: stop_all(true) ... load ... adopt_kept)
    const std::string src = read_file((hmltest::source_dir() / "src" / "project.cpp").u8string(), 4u << 20).value_or("");
    const size_t at = src.find("int Project::restart_drivers()");
    REQUIRE(at != std::string::npos);
    const std::string body = src.substr(at, src.find("\n}", at) - at);
    const size_t stop = body.find("drivers().stop_all(true)"), load = body.find("load_drivers_and_transfers(root_)"), adopt = body.find("drivers().adopt_kept()");
    REQUIRE(stop != std::string::npos);
    REQUIRE(load != std::string::npos);
    REQUIRE(adopt != std::string::npos);
    CHECK(stop < load);
    CHECK(load < adopt);
}

// ================================================================ review 5, SAF16: the press was not written

TEST_CASE("held button: a press refused because the device is away leaves no release to send when it is back")
{
    Jog j;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    plc->down();
    j.f.on(j.button);                                            // the press: not written (no connection)
    j.rt.advance(100);
    CHECK(j.cmd->get_number() == 0);
    j.f.pressed = false;
    j.rt.advance(100);
    CHECK(j.releases->get_number() == 1);                        // the rest of on_release ran
    // (the release was kept as "must arrive": a 0 went to the PLC at the reconnect although the 1 never had)
    CHECK(plc->kept_writes().empty());
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Release waiting") == std::string::npos);
    CHECK(write_watch_text().find("Not sent: cmd (no connection)") != std::string::npos);     // (the press, as before)
    plc->connect();
    drivers().poll(millis());
    CHECK(plc->queue.empty());
    CHECK(plc.wire().empty());

    // the device comes back while the finger is down: the release is written as any release
    plc->down();
    REQUIRE(ui().show_screen("s", "none"));
    j.rt.advance(50);
    j.f.on(j.button);
    j.rt.advance(100);
    CHECK(j.cmd->get_number() == 0);
    plc->connect();
    j.f.pressed = false;
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].value == 0);
    plc->answer();

    // a press that was written, and then the connection goes: its release is kept, as ever
    REQUIRE(ui().show_screen("s", "none"));
    j.rt.advance(50);
    j.f.on(j.button);
    j.rt.advance(100);
    REQUIRE(j.cmd->get_number() == 1);
    plc->answer();
    plc->down();
    j.f.pressed = false;
    j.rt.advance(100);
    CHECK(plc->kept_writes() == std::vector<std::string>{ "cmd" });
    write_watch_reset();
}

}
