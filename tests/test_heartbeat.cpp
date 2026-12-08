// The heartbeat of a PLC driver (driver.hpp, README "Heartbeat"): a number the main loop counts up and writes to the
// PLC, so that the PLC sees when the HMI is gone or frozen - and drops what only the HMI may hold ON (a jog).
#include <doctest.h>
#include "check.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "util.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

// A PLC driver as the real ones are, without a PLC: what it would send is in `queue` (test_held_buttons.cpp has one too).
class BeatPlc final : public Driver {
public:
    struct W { Tag* tag; double value; };
    const char* type() const override { return "modbus_tcp"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    bool writes_waiting() override { return !queue.empty(); }
    bool writes_tag(const Tag& t) const override { return writable && &t == mapped; }
    void map(Tag* t)
    {
        mapped = t;
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) queue.push_back({ &tag, v.num }); }, true);
    }
    void connect() { link_set(true); }
    void read_once() { link_polled(); }
    void down() { link_set(false); queue.clear(); }
    void answer(WriteResult r = WriteResult::Sent)
    {
        for(const W& w : queue) { write_done(*w.tag, Value::number(w.value), r); if(r == WriteResult::Sent) wire.push_back(w.value); }
        queue.clear();
    }
    void misfit() { for(const W& w : queue) refuse_write(w.tag->name(), "does not fit"); queue.clear(); }
    void plc_says_bit() { heartbeat_on_bit(); }              // (an EtherNet/IP BOOL, an OPC UA Boolean node)
    Tag* mapped = nullptr;
    bool writable = true;
    std::vector<W> queue;
    std::vector<double> wire;
};

std::mutex s_lock;
std::vector<std::string> s_log;
void capture(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(s_lock); s_log.push_back(m); }
int said(const std::string& part)
{
    std::lock_guard<std::mutex> l(s_lock);
    return static_cast<int>(std::count_if(s_log.begin(), s_log.end(), [&](const std::string& m) { return m.find(part) != std::string::npos; }));
}

struct Beat {
    Runtime rt;
    BeatPlc* d = nullptr;
    Tag* beat = nullptr;
    uint32_t now = 100000;
    explicit Beat(const std::string& settings = R"({ "heartbeat_tag": "hmi_beat" })", bool make_int = true)
    {
        { std::lock_guard<std::mutex> l(s_lock); s_log.clear(); }
        set_log_sink(capture);
        write_notices_clear();
        beat = make_int ? rt.tag("hmi_beat", TagType::Int, 0) : rt.tag("hmi_beat", TagType::Bool, 0);
        auto p = std::make_unique<BeatPlc>();
        p->set_name("plc");
        d = p.get();
        d->down();
        d->map(beat);
        drivers().add(std::move(p));
        setup_ok = d->heartbeat_setup(json::parse(settings));
    }
    ~Beat()
    {
        d->down();
        set_log_sink(nullptr);
        write_notices_clear();
    }
    bool setup_ok = false;
    // the main loop's timer: the time goes on by ms, and the heartbeat is looked at (DriverRegistry::heartbeat_tick, from a timer of main.cpp)
    void tick(uint32_t ms) { now += ms; d->heartbeat_tick(now); rt.pump(); }
    void up() { d->connect(); d->read_once(); for(int i = 0; i < 3; i++) rt.pump(); }
    std::vector<double> sent() { d->answer(); return d->wire; }
};

} // namespace

TEST_CASE("heartbeat: the main loop counts it up every heartbeat_ms and it goes out through the driver's normal write path")
{
    Beat b(R"({ "heartbeat_tag": "hmi_beat", "heartbeat_ms": 500 })");
    REQUIRE(b.setup_ok);
    CHECK(b.d->heartbeat_ms() == 500);
    CHECK(b.d->heartbeat_wrap() == 32767);
    b.up();
    b.tick(0);                                          // the first beat at once
    CHECK(b.beat->get_number() == 0);
    b.tick(200);
    b.tick(200);                                        // (400 ms: not yet)
    CHECK(b.beat->get_number() == 0);
    b.tick(100);
    CHECK(b.beat->get_number() == 1);
    b.tick(500);
    CHECK(b.sent() == std::vector<double>{ 0, 1, 2 });
    // what the operation log records is what a person did: the heartbeat is no one's (it does not go through an action)
    CHECK(said("hmi_beat") == 1);                      // (the line of the start, and none for each beat)
}

TEST_CASE("heartbeat: the default is a beat a second; it stops when the main loop does not run, and does not catch up")
{
    Beat b;
    REQUIRE(b.setup_ok);
    CHECK(b.d->heartbeat_ms() == 1000);
    b.up();
    b.tick(0);
    b.tick(1000);
    CHECK(b.sent() == std::vector<double>{ 0, 1 });
    // the screen freezes for 10 s: no timer of the main loop runs, nothing is written - the driver's thread does not count
    b.now += 10000;
    b.rt.pump();
    CHECK(b.sent() == std::vector<double>{ 0, 1 });
    CHECK(b.beat->get_number() == 1);
    // the loop runs again: one beat, the next a whole interval later (not ten at once)
    b.tick(0);
    b.tick(999);
    CHECK(b.sent() == std::vector<double>{ 0, 1, 2 });
    b.tick(1);
    CHECK(b.sent() == std::vector<double>{ 0, 1, 2, 3 });
}

TEST_CASE("heartbeat: it wraps at 32767, or at the tag's max when that is lower")
{
    Runtime rt;
    Tag* t = rt.tag("b", TagType::Int, 0, 0, 3);
    double wrap = 0;
    CHECK(Driver::heartbeat_tag_problem(*t, &wrap).empty());
    CHECK(wrap == 3);
    Tag* f = rt.tag("f", TagType::Float, 0);
    CHECK(Driver::heartbeat_tag_problem(*f, &wrap).empty());
    CHECK(wrap == 32767);
    Tag* big = rt.tag("big", TagType::Int, 0, -10, 100000);
    CHECK(Driver::heartbeat_tag_problem(*big, &wrap).empty());
    CHECK(wrap == 32767);
    CHECK(Driver::heartbeat_tag_problem(*rt.tag("from1", TagType::Int, 1, 1, 10)).find("do not take 0 and 1") != std::string::npos);
    CHECK(Driver::heartbeat_tag_problem(*rt.tag("bit", TagType::Bool, 0)).find("a bool tag cannot be a heartbeat") != std::string::npos);
    CHECK(Driver::heartbeat_tag_problem(*rt.tag("txt", "")).find("a string tag") != std::string::npos);
}

TEST_CASE("heartbeat: counted 0, 1, 2, 3 and 0 again for a tag of max 3")
{
    Beat b;
    Tag* lim = b.rt.tag("small_beat", TagType::Int, 0, 0, 3);
    b.d->map(lim);
    REQUIRE(b.d->heartbeat_setup(json::parse(R"({ "heartbeat_tag": "small_beat" })")));
    CHECK(b.d->heartbeat_wrap() == 3);
    b.up();
    for(int i = 0; i < 6; i++) b.tick(i ? 1000 : 0);
    CHECK(b.sent() == std::vector<double>{ 0, 1, 2, 3, 0, 1 });
}

TEST_CASE("heartbeat: written only while the link is up and after the first read; a lost connection is said once")
{
    Beat b;
    REQUIRE(b.setup_ok);
    b.tick(0);
    b.tick(1000);                                       // no connection: nothing is written, the tag stays
    CHECK(b.d->queue.empty());
    CHECK(b.beat->get_number() == 0);
    CHECK(write_notices(millis(), 60000).empty());      // (and "Not sent" is not said for every beat)
    b.d->connect();                                     // connected, the device not read yet: nothing
    b.rt.pump();
    b.tick(1000);
    CHECK(b.d->queue.empty());
    b.d->read_once();
    for(int i = 0; i < 3; i++) b.rt.pump();
    b.tick(1000);
    b.tick(1000);
    CHECK(b.sent() == std::vector<double>{ 0, 1 });
    // the connection goes: the beats stop - said once, not at every beat
    b.d->down();
    for(int i = 0; i < 5; i++) b.tick(1000);
    CHECK(b.d->queue.empty());
    CHECK(said("the heartbeat 'hmi_beat' stops (not connected)") == 1);
    CHECK(write_notices(millis(), 60000).empty());
    // back, but not read on this connection yet: still no beat - a reconnect is a start (review 5 re-check, P3: the read
    // of the first connection counted, and the beats went out at once)
    b.d->connect();
    for(int i = 0; i < 3; i++) b.tick(1000);
    CHECK_FALSE(b.d->takes_writes());
    CHECK(b.d->queue.empty());
    CHECK(b.sent() == std::vector<double>{ 0, 1 });
    // read again: it goes on from where it was
    b.d->read_once();
    for(int i = 0; i < 3; i++) b.rt.pump();
    b.tick(0);
    CHECK(b.sent() == std::vector<double>{ 0, 1, 2 });
    // a beat set just before the connection goes, handed to the driver after: no "Not sent", nothing lasting, no log line
    b.now += 1000;
    b.d->heartbeat_tick(b.now);
    b.d->down();
    b.rt.pump();
    CHECK(b.d->queue.empty());
    CHECK(write_notices(millis(), 60000).empty());
    CHECK(said("not connected: 'hmi_beat'") == 0);
}

TEST_CASE("heartbeat: a refusal of the device is said once (the log and the badge), and again after it was taken")
{
    Beat b;
    REQUIRE(b.setup_ok);
    b.up();
    for(int i = 0; i < 4; i++) {
        b.tick(i ? 1000 : 0);
        b.d->answer(Driver::WriteResult::Refused);
    }
    CHECK(said("the heartbeat 'hmi_beat' is refused by the device") == 1);
    auto notices = write_notices(millis(), 60000);
    REQUIRE(notices.size() == 1);
    CHECK(notices[0].tag == "hmi_beat");
    CHECK(notices[0].why == WriteProblem::Refused);
    write_notices_clear();
    b.tick(1000);
    b.d->answer(Driver::WriteResult::Refused);
    CHECK(write_notices(millis(), 60000).empty());      // (not posted again at the next beat)
    // the device takes it again: said, and a later refusal is said again
    b.tick(1000);
    b.d->answer(Driver::WriteResult::Sent);
    CHECK(said("the device takes the heartbeat 'hmi_beat' again") == 1);
    b.tick(1000);
    b.d->answer(Driver::WriteResult::NoAnswer);
    b.tick(1000);
    b.d->answer(Driver::WriteResult::NoAnswer);
    CHECK(said("the heartbeat 'hmi_beat' gets no answer") == 1);
    // a value that does not fit the address (the driver does not send it): once too
    b.tick(1000);
    b.d->answer(Driver::WriteResult::Sent);
    b.tick(1000);
    b.d->misfit();
    b.tick(1000);
    b.d->misfit();
    CHECK(said("the heartbeat 'hmi_beat' does not fit the address") == 1);
    CHECK(said("writing 'hmi_beat': does not fit") == 0);
}

TEST_CASE("heartbeat: off without a tag; a bool tag, an unknown tag or one the driver does not write is an error and no heartbeat")
{
    {
        Beat b(R"({ "heartbeat_ms": 500 })");
        CHECK_FALSE(b.setup_ok);
        CHECK(b.d->heartbeat_tag() == nullptr);
        b.up();
        b.tick(0);
        CHECK(b.d->queue.empty());
    }
    {
        Beat b(R"({ "heartbeat_tag": "hmi_beat" })", false);
        CHECK_FALSE(b.setup_ok);
        CHECK(said("heartbeat_tag \"hmi_beat\": a bool tag cannot be a heartbeat") == 1);
        CHECK(said("the driver runs WITHOUT a heartbeat") == 1);
    }
    {
        Beat b(R"({ "heartbeat_tag": "nobody" })");
        CHECK_FALSE(b.setup_ok);
        CHECK(said("heartbeat_tag \"nobody\": there is no such tag") == 1);
    }
    {
        Beat b;
        b.d->writable = false;                          // (read only, or outside write_ranges)
        CHECK_FALSE(b.d->heartbeat_setup(json::parse(R"({ "heartbeat_tag": "hmi_beat" })")));
        CHECK(said("this driver does not write it") == 1);
    }
    {
        Beat b(R"({ "heartbeat_tag": "hmi_beat", "heartbeat_ms": 5 })");
        REQUIRE(b.setup_ok);
        CHECK(b.d->heartbeat_ms() == 100);              // (the nearest allowed: 100 .. 60000)
    }
}

TEST_CASE("heartbeat: the Modbus driver writes only a row of its map that is written and inside write_ranges (DriverRegistry::check)")
{
    Runtime rt;
    rt.tag("beat", TagType::Int, 0);
    rt.tag("other", TagType::Int, 0);
    { std::lock_guard<std::mutex> l(s_lock); s_log.clear(); }
    set_log_sink(capture);
    const json cfgs = json::parse(R"([
        { "type": "modbus_tcp", "name": "in", "host": "127.0.0.1", "heartbeat_tag": "beat", "write_ranges": [ "holding:0-9" ],
          "map": [ { "tag": "beat", "area": "holding", "addr": 5 } ] },
        { "type": "modbus_tcp", "name": "outside", "host": "127.0.0.1", "heartbeat_tag": "beat", "write_ranges": [ "holding:0-9" ],
          "map": [ { "tag": "beat", "area": "holding", "addr": 50 } ] },
        { "type": "modbus_tcp", "name": "ro", "host": "127.0.0.1", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "area": "holding", "addr": 5, "access": "ro" } ] },
        { "type": "modbus_tcp", "name": "none", "host": "127.0.0.1", "heartbeat_tag": "beat", "map": [ { "tag": "other", "area": "holding", "addr": 5 } ] },
        { "type": "modbus_tcp", "name": "off", "enabled": false, "host": "127.0.0.1", "heartbeat_tag": "beat", "map": [ { "tag": "other", "area": "holding", "addr": 5 } ] },
        { "type": "modbus_tcp", "name": "off_ok", "enabled": false, "host": "127.0.0.1", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "area": "holding", "addr": 5 } ] } ])");
    DriverRegistry reg;
    reg.register_builtins();
    reg.check(&cfgs);
    set_log_sink(nullptr);
    CHECK(said("driver 'in' (modbus_tcp): heartbeat_tag") == 0);
    CHECK(said("driver 'outside' (modbus_tcp): heartbeat_tag \"beat\": this driver does not write it") == 1);
    CHECK(said("driver 'ro' (modbus_tcp): heartbeat_tag \"beat\": this driver does not write it") == 1);
    CHECK(said("driver 'none' (modbus_tcp): heartbeat_tag \"beat\": this driver does not write it") == 1);
    // a switched-off driver too, as the designer says it and as every other check of a driver's settings counts it
    // (System > Driver switches it on; review of #486, Q5B-7)
    CHECK(said("driver 'off' (modbus_tcp): heartbeat_tag \"beat\": this driver does not write it") == 1);
    CHECK(said("the driver runs WITHOUT a heartbeat when it is switched on") == 1);
    CHECK(said("driver 'off_ok'") == 0);
    // a real driver, made and not started: the heartbeat is set up from its settings
    std::unique_ptr<Driver> d = make_modbus_tcp_driver(cfgs[0]);
    REQUIRE(d);
    d->set_name("in");
    CHECK(d->heartbeat_setup(cfgs[0]));
    CHECK(d->heartbeat_tag() == tags().find("beat"));
    CHECK(Driver::heartbeat_type("opcua_client"));
    CHECK(Driver::heartbeat_type("ethernet_ip"));
    CHECK_FALSE(Driver::heartbeat_type("mqtt"));
    CHECK_FALSE(Driver::heartbeat_type("sim"));
}

namespace {
struct CheckDir {
    hmltest::TempDir tmp{ "hml_heartbeat_check" };
    std::filesystem::path dir = tmp.path();
    void check(const std::string& project, std::vector<std::string>& problems, std::vector<std::string>& advice)
    {
        { std::ofstream f(dir / "project.json", std::ios::binary); f << project; }
        std::vector<CheckProblem> adv;
        for(const CheckProblem& p : check_project((dir / "project.json").generic_string(), nullptr, nullptr, &adv)) problems.push_back(p.line());
        for(const CheckProblem& p : adv) advice.push_back(p.line());
    }
};
bool has(const std::vector<std::string>& lines, const std::string& part)
{
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
}
std::string project_with(const std::string& driver_extra, const std::string& beat_type = "int", bool held = true)
{
    return R"({ "start_screen": "s", "tags": [ { "name": "jog", "type": "bool" }, { "name": "beat", "type": ")" + beat_type + R"(" } ],
      "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "127.0.0.1", "write_ranges": [ "coil:0-9", "holding:0-9" ],
                     "map": [ { "tag": "jog", "area": "coil", "addr": 1 }, { "tag": "beat", "area": "holding", "addr": 5 } ])" + driver_extra + R"( } ],
      "screens": [ { "name": "s", "children": [ { "type": "button", "x": 0, "y": 0, "w": 100, "h": 50, "text": "JOG",
          )" + (held ? R"("on_press": { "action": "set", "tag": "jog", "value": true }, "on_release": { "action": "set", "tag": "jog", "value": false })"
                     : R"("on_click": { "action": "toggle", "tag": "jog" })") + R"( } ] } ] })";
}
} // namespace

TEST_CASE("check: the heartbeat's tag and interval; held buttons without a heartbeat are advised" * doctest::test_suite("safety"))
{
    {
        CheckDir c;
        std::vector<std::string> p, a;
        c.check(project_with(R"(, "heartbeat_tag": "beat")"), p, a);
        CHECK_MESSAGE(p.empty(), (p.empty() ? "" : p[0]));
        CHECK_FALSE(has(a, "heartbeat"));
    }
    {
        CheckDir c;
        std::vector<std::string> p, a;
        c.check(project_with(""), p, a);
        CHECK(p.empty());
        CHECK(has(a, "drivers: the screens have buttons that are held down (on_press / on_release) and no PLC driver has a heartbeat"));
    }
    {
        CheckDir c;                                     // (no held button: nothing to advise)
        std::vector<std::string> p, a;
        c.check(project_with("", "int", false), p, a);
        CHECK_FALSE(has(a, "heartbeat"));
    }
    {
        CheckDir c;
        std::vector<std::string> p, a;
        c.check(project_with(R"(, "heartbeat_tag": "beat")", "bool"), p, a);
        CHECK(has(p, "drivers[0] (plc): heartbeat_tag \"beat\" is a bool tag: the heartbeat counts 0, 1, 2 ... (an int tag)"));
    }
    {
        CheckDir c;
        std::vector<std::string> p, a;
        c.check(project_with(R"(, "heartbeat_tag": "ghost", "heartbeat_ms": 20)"), p, a);
        CHECK(has(p, "drivers[0] (plc): heartbeat_tag: unknown tag \"ghost\""));
        CHECK(has(a, "drivers[0] (plc): heartbeat_ms 20: 100 .. 60000 (a whole number) - 100 is used"));
    }
    {
        CheckDir c;
        std::vector<std::string> p, a;
        c.check(project_with(R"(, "heartbeat_ms": 500)"), p, a);
        CHECK(has(a, "heartbeat_ms without heartbeat_tag"));
    }
    {
        CheckDir c;                                     // (a driver that has no heartbeat: an unknown key)
        std::vector<std::string> p, a;
        c.check(R"({ "start_screen": "s", "tags": [ { "name": "beat", "type": "int" } ],
            "drivers": [ { "type": "mqtt", "host": "h", "tls": false, "heartbeat_tag": "beat" } ], "screens": [ { "name": "s", "children": [] } ] })", p, a);
        CHECK(has(p, "unknown key \"heartbeat_tag\""));
    }
}

TEST_CASE("heartbeat: on a bit it never changes - every driver type says so (--check, the runtime) and writes no beat" * doctest::test_suite("safety"))
{
    Runtime rt;
    rt.tag("beat", TagType::Int, 0);
    { std::lock_guard<std::mutex> l(s_lock); s_log.clear(); }
    set_log_sink(capture);
    // each: a bit of the map, then the same driver with a word (no problem)
    const json cfgs = json::parse(R"([
        { "type": "modbus_tcp", "name": "mb_coil", "host": "h", "heartbeat_tag": "beat", "write_ranges": [ "coil:0-9" ], "map": [ { "tag": "beat", "area": "coil", "addr": 5 } ] },
        { "type": "modbus_rtu", "name": "mb_bool", "device": "COM9", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "area": "coil", "addr": 5 } ] },
        { "type": "modbus_tcp", "name": "mb_word", "host": "h", "heartbeat_tag": "beat", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "beat", "area": "holding", "addr": 5 } ] },
        { "type": "slmp", "name": "slmp_m", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "M100" } ] },
        { "type": "slmp", "name": "slmp_y", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "Y1F" } ] },
        { "type": "slmp", "name": "slmp_d", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "D100" } ] },
        { "type": "fins", "name": "fins_bit", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "CIO100.05" } ] },
        { "type": "fins", "name": "fins_dm", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "DM100" } ] },
        { "type": "s7", "name": "s7_dbx", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "DB1.DBX0.0" } ] },
        { "type": "s7", "name": "s7_m", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "M0.1" } ] },
        { "type": "s7", "name": "s7_dbw", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "DB1.DBW0" } ] },
        { "type": "enip", "name": "enip_bitof", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "Flags.5" } ] },
        { "type": "enip", "name": "enip_bool", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "HmiBeat", "dtype": "bool" } ] },
        { "type": "enip", "name": "enip_dint", "host": "h", "heartbeat_tag": "beat", "map": [ { "tag": "beat", "addr": "HmiBeat", "dtype": "dint" } ] } ])");
    DriverRegistry reg;
    reg.register_builtins();
    reg.check(&cfgs);
    set_log_sink(nullptr);
    for(const char* bit : { "mb_coil", "mb_bool", "slmp_m", "slmp_y", "fins_bit", "s7_dbx", "s7_m", "enip_bitof", "enip_bool" })
        CHECK_MESSAGE(said(std::string("driver '") + bit + "' (") > 0, bit);
    CHECK(said("the heartbeat must be a word: a bit never changes") == 9);
    for(const char* word : { "mb_word", "slmp_d", "fins_dm", "s7_dbw", "enip_dint" }) CHECK_MESSAGE(said(std::string("driver '") + word + "'") == 0, word);
    // the runtime: no heartbeat on a bit
    std::unique_ptr<Driver> d = make_modbus_tcp_driver(cfgs[0]);
    REQUIRE(d);
    CHECK(d->writes_tag(*tags().find("beat")));
    CHECK(d->writes_tag_as_bit(*tags().find("beat")));
    CHECK_FALSE(d->heartbeat_setup(cfgs[0]));
}

TEST_CASE("heartbeat: the PLC says its address is a BOOL (EtherNet/IP, OPC UA): said once, and no beat is written any more")
{
    Beat b;
    REQUIRE(b.setup_ok);
    b.up();
    b.tick(0);
    CHECK(b.sent() == std::vector<double>{ 0 });
    b.d->plc_says_bit();
    b.d->plc_says_bit();
    for(int i = 0; i < 3; i++) b.tick(1000);
    CHECK(b.sent() == std::vector<double>{ 0 });
    CHECK(said("the heartbeat must be a word: a bit never changes") == 1);
    auto notices = write_notices(millis(), 60000);
    REQUIRE(notices.size() == 1);
    CHECK(notices[0].why == WriteProblem::DoesNotFit);
}
