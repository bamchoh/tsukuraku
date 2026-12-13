// A tag made from tags a device reads - a script's result (#718): "from" greys it and holds its alarms as they are, and
// an alarm on a tag a script computed from values the PLC has not given yet waits for them, with or without "from".
#include <doctest.h>
#include "alarm.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "script.hpp"
#include "temp_dir.hpp"
#include "write_tag.hpp"

#include <filesystem>
#include <fstream>
#include <memory>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

class Plc final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    void map(Tag* t)
    {
        t->set_device({ name(), true, true });
        t->set_device_fed(true);
    }
    void up() { link_set(true); link_polled(); }
    void down() { link_set(false); }
};

struct Cleanup {
    hmltest::TempDir tmp{ "hml_tag_from_test" };
    ~Cleanup()
    {
        scripts().clear();
        alarms().clear();
        drivers().stop_all();
        comm_watch_configure(nullptr);
    }
    std::string base() const { return tmp.path().generic_string(); }
};

Plc* add_plc(const char* name = "plc")
{
    auto p = std::make_unique<Plc>();
    Plc* raw = p.get();
    raw->set_name(name);
    drivers().add(std::move(p));
    return raw;
}

double tagnum(const char* name) { Tag* t = tags().find(name); return t ? t->get_number() : -999; }

} // namespace

TEST_SUITE("safety") {

TEST_CASE("from: a tag made from a PLC's tag is greyed and its alarms are not checked while that PLC is away (#718)")
{
    Runtime rt;
    Cleanup cleanup;
    Tag* flow = rt.tag("flow", TagType::Float, 0);
    Tag* total = rt.tag("total", TagType::Float, 0);
    Tag* chain = rt.tag("chain", TagType::Float, 0);          // made from total: two steps from the PLC
    Tag* local = rt.tag("local", TagType::Float, 0);          // a tag of the HMI without "from": as before
    Plc* plc = add_plc();
    plc->map(flow);
    total->set_sources({ flow });
    chain->set_sources({ total });
    plc->up();
    flow->set_from_device(Value::number(2), plc);
    const json acfg = json::parse(R"({ "items": [ { "name": "hi", "tag": "total", "condition": "gt", "value": 100, "message": "total high" } ] })");
    REQUIRE(alarms().load(&acfg, cleanup.base(), false, nullptr) == 1);
    comm_watch_configure(nullptr);
    comm_watch_poll(1000);
    CHECK_FALSE(tag_device_offline(*total));
    CHECK(tagnum("sys.alarm.unchecked") == 0);

    plc->down();
    CHECK(tag_device_offline(*total));
    CHECK(tag_device_offline(*chain));
    CHECK_FALSE(tag_device_offline(*local));
    comm_watch_poll(2000);
    comm_watch_poll(9000);                                    // (after the grace time)
    CHECK(tagnum("sys.alarm.unchecked") == 1);                // "hi" on total: what it is made from is away

    plc->up();
    CHECK_FALSE(tag_device_offline(*total));
    comm_watch_poll(10000);
    CHECK(tagnum("sys.alarm.unchecked") == 0);
}

TEST_CASE("an alarm on a tag a script computed from a value the PLC has not given yet is not raised at the start - it waits for that value (#718)")
{
    Runtime rt;
    Cleanup cleanup;
    Tag* flow = rt.tag("flow", TagType::Float, 0);
    rt.tag("total", TagType::Float, 0);                       // (no "from": the script's reads are enough for this)
    Plc* plc = add_plc();
    plc->map(flow);
    const json acfg = json::parse(R"({ "items": [ { "name": "low", "tag": "total", "condition": "lt", "value": 10, "message": "total low" } ] })");
    REQUIRE(alarms().load(&acfg, cleanup.base(), false, nullptr) == 1);
    comm_watch_configure(nullptr);
    REQUIRE(scripts().exec("tag.total = tag.flow * 60", "t"));   // flow: its initial value, the PLC has not answered
    rt.advance(3000);                                         // (past the 1.5 s a tag of the HMI is given at a start)
    comm_watch_poll(3000);
    CHECK_FALSE(alarms().active("low"));                      // was raised from flow's initial 0

    SUBCASE("the PLC's value gives a total that is not low: no alarm") {
        plc->up();
        flow->set_from_device(Value::number(5), plc);
        REQUIRE(scripts().exec("tag.total = tag.flow * 60", "t"));
        rt.advance(500);
        comm_watch_poll(3500);
        CHECK(tagnum("total") == 300);
        CHECK_FALSE(alarms().active("low"));
    }
    SUBCASE("the PLC's value gives the same low total (no change of the tag): raised once the script ran on it") {
        plc->up();
        flow->set_from_device(Value::number(0), plc);
        rt.advance(500);
        comm_watch_poll(3500);
        CHECK_FALSE(alarms().active("low"));                  // (the script has not run on the PLC's value yet)
        REQUIRE(scripts().exec("tag.total = tag.flow * 60", "t"));
        rt.advance(500);
        comm_watch_poll(4000);
        CHECK(alarms().active("low"));
    }
}

TEST_CASE("from: read from project.json; a name that is no tag is left out (#718)")
{
    Runtime rt;
    const hmltest::TempDir tmp("hml_tag_from_project");
    const fs::path dir = tmp.path();
    fs::create_directories(dir / "screens");
    std::ofstream(dir / "project.json", std::ios::binary) << R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "flow" }, { "name": "temp" }, { "name": "total", "from": [ "flow", "ghost", "temp" ] }, { "name": "plain" } ] })json";
    std::ofstream(dir / "screens" / "a.json", std::ios::binary) << R"json({ "name": "a", "children": [] })json";
    REQUIRE(project().load((dir / "project.json").generic_string()));
    const Tag* total = tags().find("total");
    REQUIRE(total);
    REQUIRE(total->sources().size() == 2);
    CHECK(total->sources()[0]->name() == "flow");
    CHECK(total->sources()[1]->name() == "temp");
    CHECK(total->follows_device());
    CHECK(tags().find("plain")->sources().empty());
    CHECK_FALSE(tags().find("plain")->follows_device());
    project().unload();
}

TEST_CASE("from: a script's value for a PLC's tag made from another PLC's tag is not written while that one is away or not read yet (#749)")
{
    Runtime rt;
    Cleanup cleanup;
    Tag* flow = rt.tag("flow", TagType::Float, 0);
    Tag* sp = rt.tag("sp", TagType::Float, 0);                // a setpoint the script computes from flow, on another PLC
    Tag* other = rt.tag("other", TagType::Float, 0);          // on the same PLC, without "from": written as before
    Plc* in = add_plc("in");
    Plc* out = add_plc("out");
    in->map(flow);
    out->map(sp);
    out->map(other);
    sp->set_sources({ flow });
    out->up();
    rt.advance(100);                                          // (a pass of the tags: the driver takes writes)
    sp->set_from_device(Value::number(0), out);
    other->set_from_device(Value::number(0), out);
    comm_watch_configure(nullptr);
    const WriteOrigin script{ WriteFrom::Script, nullptr };
    auto check = [&](Tag& t) { return write_check(t, WriteInput::exact(Value::number(7)), script); };

    // the start: flow's PLC has not answered - its value is the initial one
    WriteResult r = check(*sp);
    CHECK_FALSE(r.ok());
    CHECK(r.problem == WriteProblem::SourcesOld);
    CHECK(check(*other).ok());
    CHECK(write_check(*sp, WriteInput::exact(Value::number(7)), WriteOrigin{ WriteFrom::Action, nullptr }).ok());   // a person's: as before

    in->up();
    flow->set_from_device(Value::number(5), in);
    comm_watch_poll(1000);
    CHECK(check(*sp).ok());

    in->down();                                               // the connection lost: flow holds its last value
    CHECK_FALSE(check(*sp).ok());
    in->up();
    CHECK(check(*sp).ok());                                   // (link_polled: read on the new connection)

    SUBCASE("a script's run: refused, the tag keeps what it had") {
        in->down();
        REQUIRE(scripts().exec("tag.sp = tag.flow * 2", "t"));
        CHECK(tagnum("sp") == 0);
    }
}

TEST_CASE("tag_ok() in a script: true while the tag's value is current - its device connected and read, and the tags it is made from (#749)")
{
    Runtime rt;
    Cleanup cleanup;
    Tag* flow = rt.tag("flow", TagType::Float, 0);
    Tag* total = rt.tag("total", TagType::Float, 0);
    rt.tag("ok", TagType::Float, -1);
    rt.tag("ok_total", TagType::Float, -1);
    Plc* plc = add_plc();
    plc->map(flow);
    total->set_sources({ flow });
    comm_watch_configure(nullptr);
    const char* code = "tag.ok = tag_ok('flow') and 1 or 0; tag.ok_total = tag_ok('total') and 1 or 0";
    REQUIRE(scripts().exec(code, "t"));
    CHECK(tagnum("ok") == 0);                                 // not read since the start
    CHECK(tagnum("ok_total") == 0);

    plc->up();
    flow->set_from_device(Value::number(5), plc);
    comm_watch_poll(1000);
    REQUIRE(scripts().exec(code, "t"));
    CHECK(tagnum("ok") == 1);
    CHECK(tagnum("ok_total") == 1);

    plc->down();
    REQUIRE(scripts().exec(code, "t"));
    CHECK(tagnum("ok") == 0);
    CHECK(tagnum("ok_total") == 0);
    CHECK_FALSE(scripts().exec("local x = tag_ok('nope')", "t"));   // an unknown tag: an error, as tag.nope
}

} // TEST_SUITE
