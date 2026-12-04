// A command that is ON only while a button is pressed must go OFF in the PLC whatever happens to the button, the
// connection or the runtime while it is held; and a write that does not reach the device is said on the screen
// (review 4: S1, S2, S3, S7, S10, S14).
#include <doctest.h>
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
    bool link_polls_cyclically() const override { return true; }
    bool writes_waiting() override { return !queue.empty(); }
    void requeue_write(Tag& t, const Value& v) override { take(t, v); }
    void take(Tag& t, const Value& v) { if(accept_write(t, v)) queue.push_back({ &t, v.num }); }
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this) take(tag, v); }, true);
    }
    void connect() { link_set(true); }
    void read_once() { link_polled(); }
    void down() { link_set(false); queue.clear(); }              // (as the drivers do: what waited is gone)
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

    // it is back: the OFF goes out before what is written next
    plc->connect();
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
    // the badge is a label on the top layer, under the one of the connection
    bool found = false;
    for(uint32_t i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
        lv_obj_t* o = lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(i));
        if(lv_obj_check_type(o, &lv_label_class) && std::string(lv_label_get_text(o)).find("Not sent") != std::string::npos) found = true;
    }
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

}
