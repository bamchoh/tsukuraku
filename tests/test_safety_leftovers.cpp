// What the fixes of review 4 left open on the safety side (issue #417): a queued write lost with the connection, the
// held buttons at System > Drivers "Apply", the widgets that read their tags themselves while the device is away, the
// "No connection" alarm of every driver, and values that were limited without a word where somebody had asked for them.
#include <doctest.h>
#include "alarm.hpp"
#include "check.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "recipe.hpp"
#include "scanner.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "write_watch.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

std::vector<std::string>& journal() { static std::vector<std::string> j; return j; }

// A PLC driver as the real ones are, without a PLC: a queue that is thrown away when the connection goes.
class QueuePlc final : public Driver {
public:
    struct W { Tag* tag; double value; };
    explicit QueuePlc(const char* name, size_t room = 100) : room_(room) { set_name(name); link_set(false); }
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override { journal().push_back("stop"); }
    bool link_polls_cyclically() const override { return true; }
    bool writes_waiting() override { return false; }
    void requeue_write(Tag& t, const Value& v) override { take(t, v); }
    void take(Tag& t, const Value& v)
    {
        if(!accept_write(t, v)) return;
        journal().push_back(t.name() + "=" + v.format());
        if(queue.size() >= room_) { write_dropped(*queue.front().tag, Value::number(queue.front().value), true); queue.erase(queue.begin()); }
        queue.push_back({ &t, v.num });
    }
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this) take(tag, v); }, true);
    }
    void up(Runtime& rt) { link_set(true); link_polled(); for(int i = 0; i < 3; i++) rt.pump(); }
    void link(bool on) { link_set(on); }
    void down()                                                   // (as every driver's set_online(false))
    {
        link_set(false);
        std::vector<W> lost;
        lost.swap(queue);
        for(const W& w : lost) write_dropped(*w.tag, Value::number(w.value));
    }
    std::vector<W> queue;
private:
    size_t room_;
};

QueuePlc* add_plc(const char* name, size_t room = 100)
{
    auto d = std::make_unique<QueuePlc>(name, room);
    QueuePlc* raw = d.get();
    drivers().add(std::move(d));
    return raw;
}

struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_leftover_test_" + std::to_string(n++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempDir() { std::error_code ec; fs::remove_all(dir, ec); }
    std::string base() const { return dir.generic_string(); }
};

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

bool noticed(const char* tag, WriteProblem why)
{
    for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == tag && n.why == why) return true;
    return false;
}

} // namespace

TEST_SUITE("safety") {

// ================================================================ a write that was in the queue when the connection went

TEST_CASE("a write that waited in a driver's queue when the connection went is said on the screen; a kept release is sent again instead")
{
    Runtime rt;
    drivers().stop_all();                                         // (a driver of the same name left by another test)
    write_notices_clear();
    Tag* sp = rt.tag("sp", TagType::Int, 0);
    Tag* jog = rt.tag("jog", TagType::Bool, 1);
    QueuePlc* plc = add_plc("plc");
    plc->map(sp);
    plc->map(jog);
    plc->up(rt);

    sp->set_number(55, nullptr);                                  // a setpoint ...
    { MustArrive release; jog->set_number(0, nullptr); }          // ... and the OFF of a held button
    rt.pump();
    REQUIRE(plc->queue.size() == 2);                              // both wait in the queue
    plc->down();                                                  // the cable is pulled before they went out
    CHECK(noticed("sp", WriteProblem::NotConnected));             // (it was lost without a word)
    CHECK_FALSE(noticed("jog", WriteProblem::NotConnected));      // not lost: kept
    CHECK(plc->kept_writes() == std::vector<std::string>{ "jog" });
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: sp (no connection)") != std::string::npos);
    CHECK(write_watch_text().find("Release waiting to be sent: jog") != std::string::npos);

    plc->link(true);
    drivers().poll(millis());
    REQUIRE(plc->queue.size() == 1);                              // the release again, not the setpoint
    CHECK(plc->queue[0].tag == jog);
    plc->queue.clear();
    write_watch_reset();
    drivers().stop_all();
}

TEST_CASE("a write that gave its place in a full queue is said on the screen; a kept release that did is sent again")
{
    Runtime rt;
    drivers().stop_all();                                         // (a driver of the same name left by another test)
    write_notices_clear();
    Tag* a = rt.tag("a", TagType::Int, 0);
    Tag* b = rt.tag("b", TagType::Int, 0);
    Tag* jog = rt.tag("jog", TagType::Bool, 1);
    QueuePlc* plc = add_plc("plc", 1);                            // room for one write
    plc->map(a);
    plc->map(b);
    plc->map(jog);
    plc->up(rt);
    a->set_number(1, nullptr);
    rt.pump();
    b->set_number(2, nullptr);                                    // "a" gives its place
    rt.pump();
    CHECK(noticed("a", WriteProblem::QueueFull));
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: a (too many writes waiting)") != std::string::npos);
    plc->queue.clear();
    { MustArrive release; jog->set_number(0, nullptr); }
    rt.pump();
    a->set_number(3, nullptr);                                    // the release gives its place
    rt.pump();
    CHECK_FALSE(noticed("jog", WriteProblem::QueueFull));
    plc->queue.clear();
    drivers().poll(millis());
    REQUIRE(plc->queue.size() == 1);                              // ... and comes again
    CHECK(plc->queue[0].tag == jog);
    plc->queue.clear();
    write_watch_reset();
    drivers().stop_all();

    for(const char* lang : { "ja", "de", "zh" }) { CAPTURE(lang); CHECK(sys_text_known("too many writes waiting", lang)); }
}

// The queue is the driver's own: each one says what it throws away (Driver::write_dropped), when the connection goes
// and when the queue is full.
TEST_CASE("drivers: every PLC driver tells what it throws out of its queue - when the connection goes, when the queue is full")
{
    for(const char* name : { "driver_modbus.cpp", "driver_fins.cpp", "driver_slmp.cpp", "driver_s7.cpp", "driver_enip.cpp", "driver_opcua_client.cpp" }) {
        CAPTURE(name);
        const std::string src = read_file((hmltest::source_dir() / "src" / name).u8string(), 4u << 20).value_or("");
        REQUIRE_FALSE(src.empty());
        size_t n = 0;
        for(size_t at = src.find("write_dropped("); at != std::string::npos; at = src.find("write_dropped(", at + 1)) n++;
        CHECK(n >= 2);
        CHECK(src.find(", true);") != std::string::npos);        // (the full queue)
        // nothing empties a queue of writes without a word
        CHECK(src.find("queue_.clear()") == std::string::npos);
        CHECK(src.find("writes_.clear()") == std::string::npos);
    }
}

// ================================================================ System > Drivers "Apply" while a button is held

TEST_CASE("System > Drivers Apply (the drivers are started again): the on_release of a held button runs first and reaches the old driver")
{
    Runtime rt;
    drivers().stop_all();                                         // (a driver of the same name left by another test)
    journal().clear();
    Tag* cmd = rt.tag("cmd", TagType::Bool, 0);
    QueuePlc* plc = add_plc("plc");
    plc->map(cmd);
    plc->up(rt);
    lv_obj_t* s = ui().build_screen(json::parse(R"json({ "name": "s", "children": [
        { "type": "button", "x": 20, "y": 20, "w": 120, "h": 60, "text": "JOG",
          "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } } ] })json"), "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    // (the screen that is shown: in a run of all the tests something left by another one builds the screens again here)
    lv_obj_t* shown = lv_screen_active();
    REQUIRE(lv_obj_get_child_count(shown) == 1);
    Finger f;
    f.on(lv_obj_get_child(shown, 0));
    rt.advance(100);
    REQUIRE(cmd->get_number() == 1);
    REQUIRE(journal() == std::vector<std::string>{ "cmd=true" });

    project().restart_drivers();                                  // (what "Apply" of a driver page does)
    CHECK(cmd->get_number() == 0);
    REQUIRE(journal().size() == 3);
    CHECK(journal()[1] == "cmd=false");                           // the OFF was handed to the driver ...
    CHECK(journal()[2] == "stop");                                // ... before it was stopped
    f.pressed = false;
    rt.advance(100);
    CHECK(journal().size() == 3);                                 // (once)
    ui().unload_all();
    drivers().stop_all();
    write_watch_reset();
}

// ================================================================ widgets that read their tags themselves

TEST_CASE("stale: the widgets that read their tags themselves - chart, trend, bar_chart, xy_chart, table, datetime_input, recipe_table, meter - are greyed while the device is away")
{
    Runtime rt;
    drivers().stop_all();                                         // (a driver of the same name left by another test)
    TempDir t;
    rt.tag("level", TagType::Float, 3);
    rt.tag("count", TagType::Int, 3);
    rt.tag("when", TagType::Int, 1700000000);
    rt.tag("local", TagType::Float, 1);
    for(const char* n : { "level", "count", "when" }) tags().find(n)->set_device_driver("plc");
    QueuePlc* plc = add_plc("plc");
    plc->link(true);
    comm_watch_configure(nullptr);
    const json books = json::parse(R"({ "books": [ { "name": "b", "items": ["level", "count"], "recipes": [ { "name": "A", "values": { "level": 1, "count": 2 } } ] } ] })");
    REQUIRE(recipes().load(&books, t.base()) == 1);

    const std::vector<std::pair<const char*, const char*>> kinds = {
        { "chart", R"({ "type": "chart", "series": [ { "tag": "level" } ] })" },
        { "trend", R"({ "type": "trend", "group": "g", "tags": ["level"] })" },
        { "bar_chart", R"({ "type": "bar_chart", "group": "g", "tag": "count" })" },
        { "bar_chart target", R"({ "type": "bar_chart", "group": "g", "tag": "local", "target": { "tag": "level" } })" },
        { "xy_chart", R"({ "type": "xy_chart", "x_tag": "local", "y_tag": "level" })" },
        { "table", R"({ "type": "table", "rows": [ [ "Level", { "tag": "level" } ] ] })" },
        { "datetime_input", R"({ "type": "datetime_input", "bind": "when" })" },
        { "recipe_table", R"({ "type": "recipe_table", "book": "b" })" },
        { "meter", R"({ "type": "meter", "bind": "level" })" },
    };
    json children = json::array();
    for(const auto& k : kinds) { json w = json::parse(k.second); w["_kind"] = k.first; children.push_back(w); }
    // the same widgets on tags no driver reads: never greyed
    const size_t first_local = children.size();
    children.push_back(json::parse(R"({ "type": "chart", "series": [ { "tag": "local" } ] })"));
    children.push_back(json::parse(R"({ "type": "table", "rows": [ [ "Local", { "tag": "local" } ] ] })"));
    children.push_back(json::parse(R"({ "type": "xy_chart", "x_tag": "local", "y_tag": "local" })"));
    lv_obj_t* s = ui().build_screen(json{ { "name", "own" }, { "children", children } }, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("own", "none"));
    REQUIRE(lv_obj_get_child_count(s) == children.size());
    auto stale = [&](size_t i) { return lv_obj_has_state(lv_obj_get_child(s, static_cast<int32_t>(i)), LV_STATE_USER_4); };

    comm_watch_poll(1000);
    for(size_t i = 0; i < children.size(); i++) { CAPTURE(i); CHECK_FALSE(stale(i)); }
    plc->link(false);
    comm_watch_poll(2000);
    for(size_t i = 0; i < kinds.size(); i++) {
        CAPTURE(kinds[i].first);
        CHECK(stale(i));
        CHECK(lv_obj_get_style_opa(lv_obj_get_child(s, static_cast<int32_t>(i)), LV_PART_MAIN) < LV_OPA_COVER);      // drawn greyed, as the widgets with "bind"
    }
    for(size_t i = first_local; i < children.size(); i++) { CAPTURE(i); CHECK_FALSE(stale(i)); }
    plc->link(true);
    comm_watch_poll(3000);
    for(size_t i = 0; i < kinds.size(); i++) { CAPTURE(kinds[i].first); CHECK_FALSE(stale(i)); }

    // a tag the connected device refuses to give ("No value") greys them too
    tags().find("level")->set_device_refused(true);
    comm_watch_poll(4000);
    CHECK(stale(0));
    CHECK(stale(5));
    CHECK_FALSE(stale(2));                                        // (the bar chart of "count")
    tags().find("level")->set_device_refused(false);

    comm_watch_configure(nullptr);
    ui().unload_all();
    recipes().clear();
    drivers().stop_all();
}

// A new view that looks its tags up itself has to say which it shows (ui_shows_tags), or it stays bright on old values.
TEST_CASE("stale: every view that looks tags up by itself tells the UI which it shows")
{
    // (log_view: "filter_tag" is not a value it shows; the alarm views show alarms - "Alarms not checked" says theirs)
    for(const char* name : { "trend_view.cpp", "bar_chart_view.cpp", "xy_chart_view.cpp", "table_view.cpp", "datetime_view.cpp", "recipe_view.cpp", "ui_widget.cpp" }) {
        CAPTURE(name);
        const std::string src = read_file((hmltest::source_dir() / "src" / name).u8string(), 4u << 20).value_or("");
        REQUIRE_FALSE(src.empty());
        CHECK(src.find("ui_shows_tags(") != std::string::npos);
    }
    size_t views = 0;
    for(const auto& e : fs::directory_iterator(hmltest::source_dir() / "src")) {
        const std::string file = e.path().filename().string();
        if(file.size() < 9 || file.compare(file.size() - 9, 9, "_view.cpp") != 0) continue;
        views++;
        const std::string src = read_file(e.path().u8string(), 4u << 20).value_or("");
        if(src.find("tags().find(") == std::string::npos) continue;
        if(file == "log_view.cpp") continue;
        CAPTURE(file);
        CHECK(src.find("ui_shows_tags(") != std::string::npos);
    }
    CHECK(views >= 8);
}

// ================================================================ SAF16: "No connection" is an alarm

TEST_CASE("comm alarm: every driver with a connection has a \"No connection\" alarm - raised after 5 s, one alarm for a link that comes and goes, cleared when it is back")
{
    Runtime rt;
    drivers().stop_all();                                         // (a driver of the same name left by another test)
    const json drv = json::parse(R"([
        { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1" },
        { "type": "sim", "items": [] },
        { "type": "opcua_server", "name": "srv" },
        { "type": "fins", "name": "quiet", "host": "192.0.2.2", "comm_alarm": false },
        { "type": "s7", "name": "press", "host": "192.0.2.3", "enabled": false },
        { "type": "mqtt", "name": "broker", "host": "192.0.2.4",
          "comm_alarm": { "severity": "warning", "message": "Broker away", "delay_ms": 0, "clear_delay_ms": 0, "ack": false, "nonsense": 1 } }
    ])");
    const json items = comm_alarm_items(&drv);
    REQUIRE(items.size() == 2);
    CHECK(items[0]["name"] == "comm.plc");
    CHECK(items[0]["tag"] == "sys.comm.lost.plc");
    CHECK(items[0]["severity"] == "critical");
    CHECK(items[0]["message"] == "No connection: plc");
    CHECK(items[0]["delay_ms"] == 5000);
    CHECK(items[0]["clear_delay_ms"] == 5000);
    CHECK(items[1]["name"] == "comm.broker");
    CHECK(items[1]["severity"] == "warning");
    CHECK(items[1]["message"] == "Broker away");
    CHECK_FALSE(items[1].contains("nonsense"));

    // an alarm like the others: in the project's "alarms" (here without a history: the test is not about the file)
    rt.tag("hot", TagType::Bool, 0);
    const json section = json::parse(R"({ "enabled": false, "items": [ { "name": "hot", "tag": "hot" } ] })");
    std::vector<std::string> events;
    REQUIRE(alarms().load(&section, "", false, &drv) == 3);
    alarms().set_listener([&](const AlarmEvent& e) { if(e.name.rfind("comm.", 0) == 0) events.push_back(e.name + " " + e.event + " " + e.severity + " " + e.message); });
    QueuePlc* plc = add_plc("plc");
    QueuePlc* broker = add_plc("broker");
    broker->link(true);
    comm_watch_configure(nullptr);
    uint32_t now = 1000;
    auto run = [&](uint32_t ms) { for(uint32_t t = 0; t < ms; t += 250) { now += 250; comm_watch_poll(now); rt.advance(250); } };

    run(4000);
    CHECK_FALSE(alarms().active("comm.plc"));                     // (connecting at the start, a short drop)
    run(2000);
    REQUIRE(alarms().active("comm.plc"));
    CHECK(events == std::vector<std::string>{ "comm.plc raised critical No connection: plc" });
    const auto st = alarms().status("comm.plc");
    REQUIRE(st.has_value());
    CHECK(st->need_ack);
    CHECK_FALSE(st->shelvable);                                   // (critical: as every critical alarm)
    CHECK(alarms().unacked_count() == 1);                         // the banner, the sound and the mail look at these
    CHECK(tags().find("sys.alarm.latest")->get().str == "No connection: plc");

    // a link that comes and goes every two seconds: still the one alarm
    for(int i = 0; i < 5; i++) { plc->link(true); run(2000); plc->link(false); run(2000); }
    CHECK(alarms().active("comm.plc"));
    CHECK(events.size() == 1);
    // back for good: cleared after 5 s
    plc->link(true);
    run(4000);
    CHECK(alarms().active("comm.plc"));
    run(2000);
    CHECK_FALSE(alarms().active("comm.plc"));
    REQUIRE(events.size() == 2);
    CHECK(events[1] == "comm.plc cleared critical No connection: plc");

    // "comm_alarm" as an object: what it says is different - here at once, a warning, nothing to acknowledge
    broker->link(false);
    run(500);
    CHECK(alarms().active("comm.broker"));
    CHECK(events.back() == "comm.broker raised warning Broker away");
    // the driver is gone (System > Drivers): it has lost nothing
    plc->link(false);
    run(500);
    CHECK(tags().find("sys.comm.lost.plc")->get_number() == 1);
    drivers().stop_all();
    run(500);
    CHECK(tags().find("sys.comm.lost.plc")->get_number() == 0);
    CHECK_FALSE(alarms().active("comm.broker"));

    alarms().set_listener(nullptr);
    alarms().clear();
    comm_watch_configure(nullptr);
}

TEST_CASE("comm alarm: none without \"drivers\" given; an alarm of the project with the same name is the project's; --check says when nothing tells a lost connection")
{
    {
        Runtime rt;
    drivers().stop_all();                                         // (a driver of the same name left by another test)
        rt.tag("x", TagType::Bool, 0);
        const json drv = json::parse(R"([ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1" } ])");
        const json own = json::parse(R"({ "enabled": false, "items": [ { "name": "comm.plc", "tag": "x", "message": "mine", "severity": "info" } ] })");
        REQUIRE(alarms().load(&own, "") == 1);
        REQUIRE(alarms().load(&own, "", false, &drv) == 1);
        tags().find("x")->set_number(1, nullptr);
        rt.advance(2000);
        const auto st = alarms().status("comm.plc");
        REQUIRE(st.has_value());
        CHECK(st->message == "mine");
        alarms().clear();
    }
    TempDir t;
    auto check = [&](const std::string& project) {
        std::ofstream(t.dir / "project.json", std::ios::binary) << project;
        std::string all;
        for(const CheckProblem& p : check_project((t.dir / "project.json").generic_string(), nullptr)) all += p.line() + "\n";
        return all;
    };
    const std::string head = R"({ "start_screen": "a", "screens": [ { "name": "a", "children": [] } ], "tags": [ { "name": "v", "type": "int" } ], )";
    const std::string map = R"("map": [ { "tag": "v", "area": "holding", "addr": 0, "access": "ro" } ])";
    // the badge is off and there is no alarm: said
    std::string out = check(head + R"("comm_warning": false, "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1", )" + map + " } ] }");
    CHECK(out.find("a lost connection is said nowhere") != std::string::npos);
    CHECK(out.find("has no \"alarms\"") != std::string::npos);
    out = check(head + R"("comm_warning": false, "alarms": {}, "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1", "comm_alarm": false, )" + map + " } ] }");
    CHECK(out.find("a lost connection is said nowhere") != std::string::npos);
    CHECK(out.find("\"comm_alarm\" is false") != std::string::npos);
    // one of the two is there: nothing to say
    out = check(head + R"("comm_warning": false, "alarms": {}, "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1", )" + map + " } ] }");
    CHECK(out.find("lost connection") == std::string::npos);
    out = check(head + R"("drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1", "comm_alarm": false, )" + map + " } ] }");
    CHECK(out.find("lost connection") == std::string::npos);
    // what "comm_alarm" may be
    out = check(head + R"("alarms": {}, "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1", "comm_alarm": { "severty": "info", "delay_ms": -1 }, )" + map + " } ] }");
    CHECK(out.find("comm_alarm: unknown key \"severty\"") != std::string::npos);
    CHECK(out.find("comm_alarm: delay_ms: a number of 0 or more") != std::string::npos);
    out = check(head + R"("alarms": {}, "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1", "comm_alarm": "yes", )" + map + " } ] }");
    CHECK(out.find("comm_alarm: true, false, or an object") != std::string::npos);
    out = check(head + R"("alarms": {}, "drivers": [ { "type": "sim", "items": [], "comm_alarm": true } ] })");
    CHECK(out.find("no connection to lose") != std::string::npos);
}

// ================================================================ SAF17: a value somebody asked for is not limited without a word

TEST_CASE("a value typed, scanned or given from outside that the tag's limits do not allow is not written as the nearest limit")
{
    Runtime rt;
    drivers().stop_all();                                         // (a driver of the same name left by another test)
    TempDir t;
    Tag* sp = rt.tag("sp", TagType::Int, 10, 0, 100);
    Tag* free = rt.tag("free", TagType::Int, 10);
    Tag* flag = rt.tag("flag", TagType::Bool, 0);
    Tag* text = rt.tag("text", std::string("x"));

    // the one question (Tag::outside_limits)
    CHECK(sp->outside_limits(100) == "");
    CHECK(sp->outside_limits(0) == "");
    CHECK(sp->outside_limits(100.5) == "100.5 is outside 0 .. 100");
    CHECK(sp->outside_limits(-1) == "-1 is outside 0 .. 100");
    CHECK(free->outside_limits(1e9) == "");
    CHECK(flag->outside_limits(5) == "");
    CHECK(text->outside_limits(5) == "");

    // the scanner's "tag": a code that is no number, or one outside the limits, is not written into a number tag
    const json cfg = json::parse(R"({ "tag": "sp" })");
    scanner().configure(&cfg);
    scanner().scanned("42");
    CHECK(sp->get_number() == 42);
    scanner().scanned("ABC123");                                  // (was 0)
    CHECK(sp->get_number() == 42);
    scanner().scanned("12AB");                                    // (was 12)
    CHECK(sp->get_number() == 42);
    scanner().scanned("500");                                     // (was 100)
    CHECK(sp->get_number() == 42);
    CHECK(tags().find("sys.scan.code")->get().str == "500");      // (the scan itself is there)
    scanner().clear();

    // a recipe: 12.7 for a whole-number tag was written and saved as 13
    const json books = json::parse(R"({ "books": [ { "name": "b", "items": ["sp"], "recipes": [ { "name": "A", "values": { "sp": 20 } } ] } ] })");
    REQUIRE(recipes().load(&books, t.base()) == 1);
    CHECK(recipes().check_value("sp", Value::number(12, TagType::Int)) == "");
    CHECK(recipes().check_value("sp", Value::number(12.7, TagType::Int)).find("12.7 is not a whole number") != std::string::npos);
    CHECK(recipes().set_value("b", "A", "sp", "12.7") != "");
    CHECK(recipes().set_value("b", "A", "sp", "13") == "");
    recipes().clear();

    // a text field ("bind": { "text": ... }) on a number tag: out of the limits is refused with the red note, as a
    // number field does; a slider wider than the tag's limits shows what the tag took
    lv_obj_t* s = ui().build_screen(json::parse(R"json({ "name": "w", "children": [
        { "type": "textarea", "one_line": true, "bind": { "text": "sp" } },
        { "type": "slider", "min": 0, "max": 200, "bind": "sp" } ] })json"), "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("w", "none"));
    rt.advance(50);
    lv_obj_t* ta = lv_obj_get_child(s, 0);
    lv_obj_t* slider = lv_obj_get_child(s, 1);
    lv_textarea_set_text(ta, "77");
    rt.advance(20);
    CHECK(sp->get_number() == 77);
    lv_textarea_set_text(ta, "500");
    rt.advance(20);
    CHECK(sp->get_number() == 77);                                // (was 100)
    lv_slider_set_value(slider, 180, LV_ANIM_OFF);
    lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, nullptr);
    rt.advance(20);
    CHECK(sp->get_number() == 100);                               // a slider is limited (that is what the limits are for) ...
    CHECK(lv_slider_get_value(slider) == 100);                    // ... and shows it (it stayed on 180)
    ui().unload_all();
}

}
