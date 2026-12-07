// A command that is ON only while a button is pressed must go OFF in the PLC whatever happens to the button or the
// runtime while it is held and connected; when the connection goes, nothing is kept for later and what did not arrive is
// said on the screen (review 4: S2, S3, S7, S10, S14; issue #452, rule A).
#include <doctest.h>
#include "badge.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "project.hpp"
#include "write_tag.hpp"
#include "write_watch.hpp"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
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
    void take(Tag& t, const Value& v) { if(accept_write(t, v)) queue.push_back({ &t, v.num }); }
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this) take(tag, v); }, true);
    }
    void connect() { link_set(true); }
    void read_once() { link_polled(); }
    void down() { link_set(false); queue.clear(); }              // (as the drivers do: what waited is gone)
    void report(Tag* t, double v) { t->set_number_from_device(v, this); }        // the device was read: it holds v
    void drop() { for(const W& w : queue) write_dropped(*w.tag, Value::number(w.value)); queue.clear(); }   // the connection went with these waiting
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
        // the ON: set - or, for a PLC that reads cmd, handed to it (the tag shows what is read: #483)
        REQUIRE((cmd->get_number() == 1 || cmd->resync_pending()));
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

// ---------------------------------------------------------------- the connection goes while the button is held (issue #452, rule A)
// When the connection is lost, what was in progress is dropped; a reconnect is a start - nothing is written before the
// device was read, what is read is the truth - and the HMI sends nothing by itself later. The real protection is a
// watchdog in the PLC (a heartbeat).

TEST_CASE("held button, rule A: a release made while the link is down is not kept - it is shown, and nothing is sent when the link is back")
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
    plc->report(j.cmd, 1);                                       // (read at it: the tag shows what is read - #483)
    j.rt.pump();

    plc->down();                                                 // the cable is pulled while the finger is down
    j.f.pressed = false;
    j.rt.advance(100);
    CHECK(j.releases->get_number() == 1);                        // (the rest of on_release ran)
    CHECK(plc->queue.empty());
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: cmd (no connection)") != std::string::npos);
    CHECK(j.cmd->get_number() == 1);                             // (the tag does not show an OFF the PLC never got)

    // it is back, and read: the PLC holds the ON - that is the truth now, and nothing goes out by itself
    plc->report(j.cmd, 1);
    plc->connect();
    plc->read_once();
    for(int i = 0; i < 5; i++) j.rt.pump();
    CHECK(plc->queue.empty());
    sp->set_number(66, nullptr);                                 // what is written from now on goes out alone
    j.rt.pump();
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].tag == sp);
    plc->answer();
    CHECK(plc.wire() == "cmd=1 sp=66 ");
    CHECK(j.cmd->get_number() == 1);
    // the OFF that was not sent stays on the screen - the PLC holds the ON (#452 Q2-5: it went after a while)
    write_watch_poll(millis() + kWriteNoticeMs + 1000);
    CHECK(write_watch_text().find("Not sent: cmd (no connection)") != std::string::npos);
    write_watch_reset();
}

TEST_CASE("held button, rule A: a release that waited in the queue when the link went is dropped and shown - not sent after the reconnect")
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
    plc->drop();                                                 // ... and the connection goes with it
    plc->down();
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: cmd (no connection)") != std::string::npos);
    plc->connect();
    plc->read_once();
    for(int i = 0; i < 5; i++) j.rt.pump();
    CHECK(plc->queue.empty());
    CHECK(plc.wire() == "cmd=1 ");
    write_watch_reset();
}

TEST_CASE("held button, rule A: a release the device refuses while connected is shown at once and stays; it is never asked again - the person presses again")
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
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: cmd (refused by the device)") != std::string::npos);
    CHECK(log.count("'cmd' = 0, the release of a held button, was refused by the device - it is not sent again") == 1);
    // the PLC may still hold the ON: the sign does not go by itself, and nothing is sent by itself
    for(int i = 0; i < 5; i++) j.rt.pump();
    CHECK(plc->queue.empty());
    write_watch_poll(millis() + 10 * kWriteNoticeMs);
    CHECK(write_watch_text().find("Not sent: cmd (refused by the device)") != std::string::npos);

    // the person presses again: the ON is taken, the sign goes; the next release is sent as any release
    REQUIRE(ui().show_screen("s", "none"));                      // (its on_release went to the other screen)
    j.rt.advance(50);
    j.f.on(j.button);
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].value == 1);
    plc->answer();
    write_watch_poll(millis());
    CHECK(write_watch_text().empty());
    j.f.pressed = false;
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);
    plc->answer();
    CHECK(plc.wire() == "cmd=1 cmd=1 cmd=0 ");
    write_watch_reset();
}

TEST_CASE("held button, rule A: the lasting sign of a refused release stays when the tag is refused again - pressed again while the PLC is away (#452 reg5 P1)")
{
    Jog j;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    j.press();
    plc->answer();
    j.f.pressed = false;
    j.rt.advance(100);
    plc->answer(FakePlc::WriteResult::Refused);                  // the OFF did not arrive: the PLC holds the ON
    write_watch_poll(millis());
    REQUIRE(write_watch_text().find("cmd (refused by the device)") != std::string::npos);

    // the PLC goes away; the person presses jog again: refused (no connection) - said, and the OFF that did not arrive too
    plc->down();
    REQUIRE(ui().show_screen("s", "none"));
    j.rt.advance(50);
    j.f.on(j.button);
    j.rt.advance(100);
    j.f.pressed = false;
    j.rt.advance(100);
    write_watch_poll(millis());
    CHECK(write_watch_text().find("cmd (no connection)") != std::string::npos);
    // long after: the OFF that did not arrive is still said - the newest one, not sent either (no connection: #452 Q2-5,
    // every OFF not sent is lasting; a newer lasting sign of a tag takes the place of the older)
    write_watch_poll(millis() + 10 * kWriteNoticeMs);
    CHECK(write_watch_text().find("Not sent: cmd (no connection)") != std::string::npos);

    // the PLC is back and a write of the tag is sent: the sign goes
    plc.up(j.rt);
    REQUIRE(ui().show_screen("s", "none"));
    j.rt.advance(50);
    j.press();
    plc->answer();
    write_watch_poll(millis());
    CHECK(write_watch_text().empty());
    j.f.pressed = false;
    j.rt.advance(100);
    plc->answer();
    write_watch_reset();
}

TEST_CASE("held button, rule A: the lasting sign is never pushed out by other notices - and it is the first one said (#452 reg5 P2)")
{
    Runtime rt;
    write_watch_reset();
    write_notice_post("plc", "jog", WriteProblem::Refused, true);
    for(int i = 0; i < 20; i++) write_notice_post("plc", "ro" + std::to_string(i), WriteProblem::NotWritable);
    const std::vector<WriteNotice> all = write_notices(millis(), kWriteNoticeMs);
    CHECK(all.size() == 16);                                     // (the limit holds: the oldest that are not lasting went)
    CHECK(std::count_if(all.begin(), all.end(), [](const WriteNotice& n) { return n.tag == "jog" && n.lasting; }) == 1);
    CHECK(std::count_if(all.begin(), all.end(), [](const WriteNotice& n) { return n.tag == "ro19"; }) == 1);
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: jog (refused by the device), ro19") != std::string::npos);
    write_watch_poll(millis() + 10 * kWriteNoticeMs);
    CHECK(write_watch_text().find("Not sent: jog (refused by the device)") != std::string::npos);
    CHECK(write_watch_text().find("ro19") == std::string::npos);

    // all lasting (as many as the tags of held buttons): all are kept, past the limit
    for(int i = 0; i < 20; i++) write_notice_post("plc", "hold" + std::to_string(i), WriteProblem::NoAnswer, true);
    write_notice_post("plc", "sp", WriteProblem::Refused);
    CHECK(write_notices(millis(), kWriteNoticeMs).size() == 22);
    write_notice_settle("jog");
    CHECK(write_notices(millis(), kWriteNoticeMs).size() == 21);
    write_watch_reset();
}

TEST_CASE("held button, rule A: a release that got no answer is shown and stays; it is never sent again")
{
    Jog j;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    j.press();
    plc->answer();
    j.f.pressed = false;
    j.rt.advance(100);
    plc->answer(FakePlc::WriteResult::NoAnswer);                 // (TCP: the driver closes the connection then)
    for(int i = 0; i < 5; i++) j.rt.pump();
    CHECK(plc->queue.empty());
    write_watch_poll(millis() + 10 * kWriteNoticeMs);
    CHECK(write_watch_text().find("Not sent: cmd (no answer)") != std::string::npos);
    CHECK(plc.wire() == "cmd=1 ");
    write_watch_reset();
}

TEST_CASE("held button, rule A: an ordinary write the device refuses is shown for a while only - the lasting sign is for a release")
{
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Int, 0);
    Plc plc;
    plc->map(sp);
    plc.up(rt);
    sp->set_number(5, nullptr);
    rt.pump();
    plc->answer(FakePlc::WriteResult::Refused);
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: sp (refused by the device)") != std::string::npos);
    write_watch_poll(millis() + kWriteNoticeMs + 1000);
    CHECK(write_watch_text().empty());
    CHECK(plc->queue.empty());
}

TEST_CASE("held button, rule A: while connected, the release goes out at once - before what is written after it")
{
    Jog j;
    Tag* sp = j.rt.tag("sp", TagType::Int, 0);
    Plc plc;
    plc->map(j.cmd);
    plc->map(sp);
    plc.up(j.rt);
    j.press();
    plc->answer();
    j.shown->set_number(0, nullptr);                             // the button is hidden under the finger: the OFF goes at once ...
    j.rt.advance(60);
    REQUIRE(plc->queue.size() == 1);
    sp->set_number(7, nullptr);                                  // ... and what is written after it goes after it
    j.rt.pump();
    REQUIRE(plc->queue.size() == 2);
    CHECK(plc->queue[0].tag == j.cmd);
    CHECK(plc->queue[0].value == 0);
    CHECK(plc->queue[1].tag == sp);
    plc->answer();
    CHECK(plc.wire() == "cmd=1 cmd=0 sp=7 ");
}

TEST_CASE("held button, rule A: a press refused because the device is away - its release is refused too while away, and written as any write when it is back")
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
    CHECK(j.releases->get_number() == 1);
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: cmd (no connection)") != std::string::npos);
    plc->connect();
    plc->read_once();
    for(int i = 0; i < 5; i++) j.rt.pump();
    CHECK(plc->queue.empty());

    // the device comes back (and is read on the new connection) while the finger is down: the release is written
    plc->down();
    REQUIRE(ui().show_screen("s", "none"));
    j.rt.advance(50);
    j.f.on(j.button);
    j.rt.advance(100);
    plc->connect();
    plc->read_once();
    j.rt.advance(50);
    j.f.pressed = false;
    j.rt.advance(100);
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].value == 0);
    plc->answer();
    CHECK(plc.wire() == "cmd=0 ");
    write_watch_reset();
}

TEST_CASE("held button, rule A: the drivers started again (System > Driver Apply) - a release that could not be sent is not handed to the new driver")
{
    Runtime rt;
    Tag* cmd = rt.tag("cmd", TagType::Bool, 1);
    DriverRegistry reg;
    FakePlc* made = nullptr;
    reg.register_type("fake", [&](const json&) { auto p = std::make_unique<FakePlc>(); made = p.get(); return p; });
    json cfg = json::parse(R"([ { "type": "fake", "name": "plc" } ])");
    REQUIRE(reg.load(&cfg) == 1);
    made->map(cmd);
    made->connect();
    made->read_once();
    for(int i = 0; i < 3; i++) rt.pump();
    made->down();                                                // the PLC is away ...
    { HeldRelease release; cmd->set_number(0, nullptr); }        // ... when the button is let go
    rt.pump();
    CHECK(made->queue.empty());
    reg.stop_all();                                              // "Apply": the drivers stop ...
    made = nullptr;
    REQUIRE(reg.load(&cfg) == 1);                                // ... and new ones start
    made->map(cmd);
    made->connect();
    made->read_once();
    for(int i = 0; i < 5; i++) rt.pump();
    CHECK(made->queue.empty());
    made->down();
    reg.stop_all();
    write_watch_reset();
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

    // connected: written, nothing is said - the tag shows what the PLC is read at (#483), not the value sent
    plc.up(rt);
    f.pressed = true; rt.advance(60);
    f.pressed = false; rt.advance(60);
    CHECK(run->get_number() == 0);
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].value == 1);
    write_watch_poll(millis());
    CHECK(write_watch_text().empty());

    // the PLC refuses it (a Modbus exception, an end code): said too
    plc->answer(FakePlc::WriteResult::Refused);
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: run (refused by the device)") != std::string::npos);
}

// ---------------------------------------------------------------- #452 Q2-5 / Q2-6: the lasting sign, one rule

namespace {
bool lasting_of(const std::string& tag, WriteProblem why)
{
    for(const WriteNotice& n : write_notices(millis(), kWriteNoticeMs)) if(n.tag == tag && n.lasting && n.why == why) return true;
    return false;
}
}

TEST_CASE("held button, rule A: a release made while connected but not read yet (after a reconnect) is not sent and its sign stays - it says \"not read yet\", not \"no connection\" (#452 Q2-5, review of #474 Q3-6)")
{
    Jog j;
    HeldLog log;
    Plc plc;
    plc->map(j.cmd);
    plc.up(j.rt);
    j.press();
    plc->answer();
    // the connection goes and comes back while the finger is down; the device is not read on it yet when it is let go
    plc->down();
    plc->connect();
    j.f.pressed = false;
    j.rt.advance(100);
    CHECK(plc->queue.empty());                                   // (rule A: not sent, not kept)
    CHECK(log.count("'cmd' is not written: 'plc' has not read its device yet") == 1);
    CHECK(log.count("'cmd' is the release of a held button: it is not sent later") == 1);
    CHECK(lasting_of("cmd", WriteProblem::NotReadYet));          // (connected: the PLC's lamp is on)
    CHECK_FALSE(lasting_of("cmd", WriteProblem::NotConnected));
    // the PLC keeps the ON: the sign must not go by itself (it went after 10 s)
    write_watch_poll(millis() + 10 * kWriteNoticeMs);
    CHECK(write_watch_text().find("Not sent: cmd (not read yet)") != std::string::npos);
    // read: the PLC holds the ON - still said, and nothing goes out
    plc->read_once();
    plc->report(j.cmd, 1);
    for(int i = 0; i < 5; i++) j.rt.pump();
    write_watch_poll(millis() + 10 * kWriteNoticeMs);
    CHECK(write_watch_text().find("Not sent: cmd (not read yet)") != std::string::npos);
    CHECK(plc->queue.empty());
    CHECK(plc.wire() == "cmd=1 ");
    write_watch_reset();
}

TEST_CASE("held button, rule A: the lasting sign ends when the device is READ at the value of the release - nothing is sent (#452 Q2-6)")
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
    REQUIRE(plc->queue.size() == 1);
    plc->answer(FakePlc::WriteResult::Refused);                  // the OFF did not arrive
    REQUIRE(lasting_of("cmd", WriteProblem::Refused));
    plc->report(j.cmd, 1);                                       // read: the PLC holds the ON
    j.rt.pump();
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: cmd (refused by the device)") != std::string::npos);

    // the connection goes; a value from before, and one read on the old connection, are no read of the new one
    plc->report(j.cmd, 0);
    plc->down();
    plc->connect();
    plc->read_once();
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: cmd (refused by the device)") != std::string::npos);

    // the PLC switched the output off itself (its own logic, another panel): read at 0 on this connection - the sign goes
    plc->report(j.cmd, 1);
    plc->report(j.cmd, 0);
    write_watch_poll(millis());
    CHECK(write_watch_text().empty());
    CHECK(log.count("'cmd': the device holds 0, the value of the release that was not sent") == 1);
    for(int i = 0; i < 5; i++) j.rt.pump();
    CHECK(plc->queue.empty());                                   // (a read never sends anything)
    CHECK(plc.wire() == "cmd=1 ");
    write_watch_reset();
}

TEST_CASE("held button, rule A: every way a release is not sent gives the lasting sign - not writable, a bad value, no driver, does not fit, dropped, no connection in the driver (#452 Q2-5)")
{
    Runtime rt;
    Tag* cmd = rt.tag("cmd", TagType::Bool, 1);
    Tag* lim = rt.tag("lim", TagType::Int, 0, 0, 10);
    Tag* orphan = rt.tag("orphan", TagType::Bool, 1);
    Tag* hmi = rt.tag("hmi", TagType::Int, 0, 0, 10);
    Plc plc;
    plc->map(cmd);
    plc->map(lim);
    plc.up(rt);
    orphan->set_device_driver("gone");                           // (a driver of the project that is not running)
    write_watch_reset();
    WriteOrigin by;
    by.from = WriteFrom::Release;
    {
        HeldRelease release;
        CHECK_FALSE(write_tag(*lim, WriteInput::exact(Value::number(20)), by).ok());          // 3 VALUE
        CHECK_FALSE(write_tag(*orphan, WriteInput::exact(Value::number(0)), by).ok());        // 4 no driver running
        CHECK_FALSE(write_tag(*hmi, WriteInput::exact(Value::number(20)), by).ok());          // (a tag of the HMI: no device holds an ON)
    }
    CHECK(lasting_of("lim", WriteProblem::BadValue));
    CHECK(lasting_of("orphan", WriteProblem::NotConnected));
    for(const WriteNotice& n : write_notices(millis(), kWriteNoticeMs)) if(n.tag == "hmi") CHECK_FALSE(n.lasting);

    // the driver's own answers: does not fit (an encode that knew only then), dropped when the connection went
    { HeldRelease release; cmd->set_number(0, nullptr); }
    rt.pump();
    REQUIRE(plc->queue.size() == 1);
    plc->answer(FakePlc::WriteResult::DoesNotFit);
    CHECK(lasting_of("cmd", WriteProblem::DoesNotFit));
    CHECK_FALSE(lasting_of("cmd", WriteProblem::Refused));                 // (never "refused by the device": nothing went out)
    cmd->set_number(1, nullptr);
    rt.pump();
    plc->answer();                                                         // a write of the tag was sent: the sign goes
    CHECK_FALSE(lasting_of("cmd", WriteProblem::DoesNotFit));
    { HeldRelease release; cmd->set_number(0, nullptr); }
    rt.pump();
    plc->drop();
    CHECK(lasting_of("cmd", WriteProblem::NotConnected));
    write_notice_settle("cmd");
    // handed to the driver while it is away (written before write_tag's question reached it): the driver says it
    plc->down();
    { HeldRelease release; cmd->set_number(0, nullptr); }
    rt.pump();
    CHECK(lasting_of("cmd", WriteProblem::NotConnected));
    write_watch_poll(millis() + 10 * kWriteNoticeMs);
    CHECK(write_watch_text().find("cmd (no connection)") != std::string::npos);
    CHECK(write_watch_text().find("lim (invalid value)") != std::string::npos);
    CHECK(write_watch_text().find("orphan (no connection)") != std::string::npos);
    write_watch_reset();
}

TEST_CASE("held button, rule A: F5 without the button, Driver Apply without the map row - the lasting sign of its tag goes (#452 Q2-6)")
{
    namespace fs = std::filesystem;
    static const bool registered = [] { drivers().register_builtins(); return true; }();   // (main() does this for the runtime)
    (void)registered;
    Runtime rt;
    HeldLog log;
    static std::atomic<int> n{ 0 };
    const fs::path dir = fs::temp_directory_path() / ("hml_release_sign_" + std::to_string(n++));
    fs::remove_all(dir);
    fs::create_directories(dir / "screens");
    auto write = [&](const fs::path& f, const std::string& text) { std::ofstream o(dir / f, std::ios::binary); o << text; };
    const std::string jog = R"({ "type": "button", "x": 10, "y": 10, "w": 80, "h": 40, "text": "jog",
        "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": [ { "action": "set", "tag": "cmd", "value": false } ] })";
    auto screen = [&](bool with_jog) { write("screens/s.json", std::string(R"({ "name": "s", "children": [ )") + (with_jog ? jog : R"({ "type": "label", "text": "x" })") + " ] }"); };
    auto project = [&](bool with_row) {
        write("project.json", std::string(R"({ "title": "T", "start_screen": "s", "screens": [ "screens/s.json" ],
            "tags": [ { "name": "cmd", "type": "bool" }, { "name": "other", "type": "bool" } ],
            "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "127.0.0.1", "port": 0, "write_ranges": [ "coil:0-15" ],
                           "map": [ { "tag": "other", "area": "coil", "addr": 2 })") + (with_row ? R"(, { "tag": "cmd", "area": "coil", "addr": 1 })" : "") + " ] } ] }");
    };
    screen(true);
    project(true);
    {
        Project p;
        REQUIRE(p.load((dir / "project.json").generic_u8string()));
        p.start_drivers();                                       // (port 0: not started - parked; the tags know their driver)
        REQUIRE(p.build_screens() == 1);
        REQUIRE(tags().find("cmd")->write_driver() == "plc");
        write_notices_clear();
        write_notice_release("plc", "cmd", WriteProblem::Refused, Value::number(0), nullptr);

        // F5 with the button still there: the sign stays; Driver Apply with the row still there: it stays
        REQUIRE(p.build_screens() == 1);
        CHECK(lasting_of("cmd", WriteProblem::Refused));
        p.restart_drivers();
        CHECK(lasting_of("cmd", WriteProblem::Refused));
        // Driver Apply without the row: no driver writes the tag - the sign goes
        project(false);
        p.restart_drivers();
        CHECK_FALSE(lasting_of("cmd", WriteProblem::Refused));
        CHECK(log.count("'cmd': no held button or driver writes it any more") == 1);

        // F5 without the button (the row is back): the sign goes too
        project(true);
        p.restart_drivers();
        write_notice_release("plc", "cmd", WriteProblem::Refused, Value::number(0), nullptr);
        screen(false);
        REQUIRE(p.build_screens() == 1);
        CHECK_FALSE(lasting_of("cmd", WriteProblem::Refused));

        drivers().stop_all();
        ui().unload_all();
        p.stop_logs();
        p.unload();
    }
    write_watch_reset();
    std::error_code ec;
    fs::remove_all(dir, ec);
}

TEST_CASE("the texts of the badge for a write that was not sent are translated")
{
    for(const char* lang : { "ja", "de", "zh" }) {
        CAPTURE(lang);
        set_system_language(lang);
        for(const char* en : { "Not sent", "no connection", "refused by the device", "no answer", "not in write_ranges", "does not fit the address", "too many writes waiting" }) {
            CAPTURE(en);
            CHECK(sys_text_known(en, lang));
        }
    }
    set_system_language("en");
}

}
