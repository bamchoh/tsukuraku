// A PLC tag shows only what was read from the PLC (#483). A write of a tag its device reads goes to the device and does
// not change the tag; the tag changes at the next read. A tag the device does not read ("wo") and a tag of the HMI show
// what was written, as before.
#include <doctest.h>
#include "alarm.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "script.hpp"
#include "temp_dir.hpp"
#include "ui.hpp"
#include "write_tag.hpp"

#include <memory>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

// A PLC driver as the real ones are, without a PLC: what it would send is in `queue`; the test answers and reads.
class ReadPlc final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    // reads: the device reads the tag back (a "rw" row); false: "wo"
    void map(Tag* t, bool reads = true)
    {
        t->set_device({ name(), true, reads });
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) queue.push_back({ &tag, v }); }, true);
    }
    void up(Runtime& rt) { link_set(true); link_polled(); for(int i = 0; i < 3; i++) rt.pump(); }
    void down() { link_set(false); }
    void read(Tag* t, double v) { t->set_number_from_device(v, this); }       // the device was read: it holds v
    void answer(WriteResult r)                                                 // what is in the queue went out (or not)
    {
        for(const auto& w : queue) write_done(*w.first, w.second, r);
        queue.clear();
    }
    std::vector<std::pair<Tag*, Value>> queue;
};

ReadPlc* add_plc(Runtime& rt)
{
    auto p = std::make_unique<ReadPlc>();
    ReadPlc* raw = p.get();
    raw->set_name("plc");
    drivers().add(std::move(p));
    (void)rt;
    return raw;
}

struct Done {
    ~Done() { scripts().clear(); ui().unload_all(); write_notices_clear(); drivers().stop_all(); }
};

} // namespace

TEST_CASE("a PLC tag shows only what was read: a write goes to the PLC, the tag changes at the next read; \"wo\" and HMI tags show the write (#483)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* rw = rt.tag("rw", TagType::Int, 3);
    Tag* wo = rt.tag("wo", TagType::Int, 3);
    Tag* hmi = rt.tag("hmi", TagType::Int, 3);
    ReadPlc* plc = add_plc(rt);
    plc->map(rw);
    plc->map(wo, false);
    plc->up(rt);
    int seen = 0;                                                // what the alarms, the data log and the scripts see
    rw->subscribe(SubGroup::DataLog, [&](Tag&, const Value&, const void*) { seen++; });

    for(Tag* t : { rw, wo, hmi }) CHECK(write_tag(*t, WriteInput::exact(Value::number(7)), { WriteFrom::Action }).ok());
    rt.pump();
    CHECK(rw->get_number() == 3);                                // not what was written: what was read
    CHECK(wo->get_number() == 7);                                // (nothing reads it back: what was written)
    CHECK(hmi->get_number() == 7);
    REQUIRE(plc->queue.size() == 2);                             // ... and both went to the PLC, in the order written
    CHECK(plc->queue[0].first == rw);
    CHECK(plc->queue[0].second.num == 7);
    CHECK(plc->queue[1].first == wo);
    CHECK(seen == 0);                                            // (no value of the HMI side for the alarms / data log)
    plc->answer(Driver::WriteResult::Sent);
    rt.pump();
    CHECK(rw->get_number() == 3);
    plc->read(rw, 7);                                            // the next read
    rt.pump();
    CHECK(rw->get_number() == 7);
    CHECK(seen == 1);
}

TEST_CASE("WriteResult::commanded: handed to the device without changing the tag - a tag its device reads; not \"wo\", HMI, refused" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* rw = rt.tag("rw", TagType::Int, 3);
    Tag* wo = rt.tag("wo", TagType::Int, 3);
    Tag* hmi = rt.tag("hmi", TagType::Int, 3);
    Tag* lim = rt.tag("lim", TagType::Int, 3, 0, 10);
    ReadPlc* plc = add_plc(rt);
    plc->map(rw);
    plc->map(wo, false);
    plc->map(lim);
    plc->up(rt);
    const WriteResult r = write_tag(*rw, WriteInput::exact(Value::number(7)), { WriteFrom::Script });
    CHECK(r.ok());
    CHECK(r.commanded);
    CHECK(r.value.num == 7);
    CHECK(rw->get_number() == 3);
    CHECK_FALSE(write_tag(*wo, WriteInput::exact(Value::number(7)), { WriteFrom::Script }).commanded);    // (set: the tag holds it)
    CHECK_FALSE(write_tag(*hmi, WriteInput::exact(Value::number(7)), { WriteFrom::Script }).commanded);
    CHECK_FALSE(write_tag(*lim, WriteInput::exact(Value::number(70)), { WriteFrom::Script }).commanded);  // (refused: out of range)
    plc->down();
    CHECK_FALSE(write_tag(*rw, WriteInput::exact(Value::number(8)), { WriteFrom::Script }).commanded);    // (refused: no connection)
}

TEST_CASE("a widget the person moved shows the tag again: refused, no answer, or read at another value - not what was set (#483)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* run = rt.tag("run", TagType::Bool, 0);
    Tag* sp = rt.tag("sp", TagType::Int, 40, 0, 100);
    ReadPlc* plc = add_plc(rt);
    plc->map(run);
    plc->map(sp);
    plc->up(rt);
    lv_obj_t* s = ui().build_screen(json{ { "name", "w" }, { "children", json::parse(R"json([
        { "type": "switch", "bind": "run" }, { "type": "slider", "min": 0, "max": 100, "bind": "sp" } ])json") } }, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("w", "none"));
    rt.advance(50);
    lv_obj_t* sw = lv_obj_get_child(s, 0);
    lv_obj_t* slider = lv_obj_get_child(s, 1);
    auto turn_on = [&] { lv_obj_add_state(sw, LV_STATE_CHECKED); lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, nullptr); rt.pump(); };
    auto slide = [&](int v) { lv_slider_set_value(slider, v, LV_ANIM_OFF); lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, nullptr); rt.pump(); };

    SUBCASE("the PLC refuses it: the widget shows the tag again at once") {
        turn_on();
        slide(90);
        REQUIRE(plc->queue.size() == 2);
        CHECK(lv_obj_has_state(sw, LV_STATE_CHECKED));           // (what the person set, until the result is known)
        plc->answer(Driver::WriteResult::Refused);
        rt.pump();
        CHECK_FALSE(lv_obj_has_state(sw, LV_STATE_CHECKED));
        CHECK(lv_slider_get_value(slider) == 40);
        CHECK(run->get_number() == 0);
        CHECK(sp->get_number() == 40);
    }
    SUBCASE("no answer: the same") {
        slide(90);
        plc->answer(Driver::WriteResult::NoAnswer);
        rt.pump();
        CHECK(lv_slider_get_value(slider) == 40);
        CHECK_FALSE(sp->device_refused());                       // (no "no value" mark: the tag never showed 90)
    }
    SUBCASE("written, and the PLC is read at the value it had (it kept or limited it): the widget shows that") {
        slide(90);
        plc->answer(Driver::WriteResult::Sent);
        rt.pump();
        CHECK(lv_slider_get_value(slider) == 90);                // (until the read after the write)
        plc->read(sp, 40);                                       // the tag does not change ...
        rt.pump();
        CHECK(lv_slider_get_value(slider) == 40);                // ... and the slider shows it all the same
    }
    SUBCASE("written and read at it: the widget stays") {
        slide(90);
        plc->answer(Driver::WriteResult::Sent);
        plc->read(sp, 90);
        rt.pump();
        CHECK(sp->get_number() == 90);
        CHECK(lv_slider_get_value(slider) == 90);
    }
    SUBCASE("a slider held by the finger is not moved by the reads; let go, it shows the tag") {
        lv_obj_add_state(slider, LV_STATE_PRESSED);
        plc->read(sp, 55);                                       // (another station, or a read that lags behind the finger)
        rt.pump();
        CHECK(lv_slider_get_value(slider) == 40);
        lv_obj_remove_state(slider, LV_STATE_PRESSED);
        lv_obj_send_event(slider, LV_EVENT_RELEASED, nullptr);
        CHECK(lv_slider_get_value(slider) == 55);
    }
}

// (inc / dec / toggle: read-modify-write since #531 - each press reads the PLC when its turn comes: test_rmw.cpp)

// A script reads its own writes (read your writes): what one run wrote to a tag its device reads is what that run reads
// of it - until the run ends. The tag itself is not changed: it changes at the next read (#483).
TEST_CASE("a script reads its own write in the same run - the tag, the PLC and every other reader keep the value read (#483)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* x = rt.tag("x", TagType::Int, 1);
    Tag* local = rt.tag("local", TagType::Int, 1);
    Tag* seen_x = rt.tag("seen_x", TagType::Int, 0);
    Tag* seen_local = rt.tag("seen_local", TagType::Int, 0);
    ReadPlc* plc = add_plc(rt);
    plc->map(x);
    plc->up(rt);
    REQUIRE(scripts().exec("tag.x = 5; tag['local'] = 5; tag.seen_x = tag.x; tag.seen_local = tag['local']", "s"));
    rt.pump();
    CHECK(seen_x->get_number() == 5);                            // what the run wrote
    CHECK(seen_local->get_number() == 5);                        // (a tag of the HMI: the tag holds it)
    CHECK(x->get_number() == 1);                                 // the tag: what was read
    CHECK(local->get_number() == 5);
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].second.num == 5);
}

TEST_CASE("read your writes: several writes - the last; as the pipeline wrote it; tag.x and tag[\"x\"] are one tag" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* x = rt.tag("x", TagType::Int, 3);
    Tag* f = rt.tag("f", TagType::Float, 0.5);
    Tag* seen = rt.tag("seen", "");
    ReadPlc* plc = add_plc(rt);
    plc->map(x);
    plc->map(f);
    plc->up(rt);

    SUBCASE("two writes: the last") {
        REQUIRE(scripts().exec("tag.x = 5; tag.x = 8; tag.seen = tostring(tag.x)", "s"));
        CHECK(seen->get().str == "8");
    }
    SUBCASE("the value written, not the Lua value: true to an int tag is 1, 7.0 is 7") {
        REQUIRE(scripts().exec("tag.x = true; local a = tag.x; tag.x = 7.0; tag.seen = tostring(a) .. ' ' .. tostring(tag.x)", "s"));
        CHECK(seen->get().str == "1 7");
        REQUIRE(scripts().exec("tag.f = '2.5'; tag.seen = tostring(tag.f)", "s"));   // (a text for a number tag: parsed)
        CHECK(seen->get().str == "2.5");
    }
    SUBCASE("the name in any form the script reaches the tag by: tag.x, tag['x'], a variable") {
        REQUIRE(scripts().exec("tag['x'] = 6; local n = 'x'; tag.seen = tostring(tag.x) .. ' ' .. tostring(tag[n])", "s"));
        CHECK(seen->get().str == "6 6");
    }
    SUBCASE("a sys. tag is the store's tag as any other: one of the runtime is not written, its value is read") {
        Tag* st = rt.tag("sys.screen", "main");
        Tag* mine = rt.tag("sys.x", TagType::Int, 0);
        plc->map(mine);
        REQUIRE(scripts().exec("tag['sys.x'] = 4; local ok = pcall(function() tag['sys.screen'] = 'other' end); "
                               "tag.seen = tostring(ok) .. ' ' .. tostring(tag['sys.x']) .. ' ' .. tag['sys.screen']", "s"));
        CHECK(seen->get().str == "false 4 main");
        CHECK(st->get().str == "main");
        CHECK(mine->get_number() == 0);
    }
    CHECK(x->get_number() == 3);                                 // (none of them changed the tag)
    CHECK(f->get_number() == 0.5);
}

TEST_CASE("read your writes: a refused write is not kept - out of range (an error), no connection, not read yet" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* sp = rt.tag("sp", TagType::Int, 40, 0, 100);
    Tag* seen = rt.tag("seen", "");
    ReadPlc* plc = add_plc(rt);
    plc->map(sp);
    plc->up(rt);

    SUBCASE("out of range: an error of the script, the value read (or written before) stays") {
        REQUIRE(scripts().exec("local ok = pcall(function() tag.sp = 120 end); tag.seen = tostring(ok) .. ' ' .. tostring(tag.sp)", "s"));
        CHECK(seen->get().str == "false 40");
        REQUIRE(scripts().exec("tag.sp = 50; local ok = pcall(function() tag.sp = 120 end); tag.seen = tostring(ok) .. ' ' .. tostring(tag.sp)", "s"));
        CHECK(seen->get().str == "false 50");
    }
    SUBCASE("no connection: not an error, not kept") {
        plc->down();
        REQUIRE(scripts().exec("tag.sp = 60; tag.seen = tostring(tag.sp)", "s"));
        CHECK(seen->get().str == "40");
        CHECK(plc->queue.empty());
    }
    CHECK(sp->get_number() == 40);
}

TEST_CASE("read your writes last one run: the next run, a run that failed or timed out, a coroutine resumed later" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* x = rt.tag("x", TagType::Int, 1);
    Tag* seen = rt.tag("seen", "");
    ReadPlc* plc = add_plc(rt);
    plc->map(x);
    plc->up(rt);
    const char* read = "tag.seen = tostring(tag.x)";

    SUBCASE("the next run reads the tag") {
        REQUIRE(scripts().exec("tag.x = 5", "s"));
        REQUIRE(scripts().exec(read, "r"));
        CHECK(seen->get().str == "1");
        plc->read(x, 5);                                         // the read after the write
        rt.pump();
        REQUIRE(scripts().exec(read, "r"));
        CHECK(seen->get().str == "5");
    }
    SUBCASE("a run ended by an error") {
        CHECK_FALSE(scripts().exec("tag.x = 5; error('boom')", "s"));
        REQUIRE(scripts().exec(read, "r"));
        CHECK(seen->get().str == "1");
    }
    SUBCASE("a run cut by the time limit") {
        scripts().set_timeout_ms(30);
        CHECK_FALSE(scripts().exec("tag.x = 5; while true do end", "s"));
        scripts().set_timeout_ms(500);
        REQUIRE(scripts().exec(read, "r"));
        CHECK(seen->get().str == "1");
    }
    SUBCASE("a coroutine started in one run and resumed in a later one sees the later run's writes") {
        REQUIRE(scripts().exec("co1 = coroutine.create(function() coroutine.yield(); tag.seen = tostring(tag.x) end); "
                               "co2 = coroutine.create(function() coroutine.yield(); tag.seen = tostring(tag.x) end); "
                               "tag.x = 5; coroutine.resume(co1); coroutine.resume(co2)", "s"));
        REQUIRE(scripts().exec("coroutine.resume(co1)", "later"));
        CHECK(seen->get().str == "1");                           // not the 5 of the run that started it
        REQUIRE(scripts().exec("tag.x = 9; coroutine.resume(co2)", "later2"));
        CHECK(seen->get().str == "9");
    }
    rt.pump();
    CHECK(plc->queue.size() >= 1);                               // (each write went to the PLC)
}

TEST_CASE("read your writes change nothing else: the tag, a label bound to it, an alarm on it wait for the read" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    hmltest::TempDir tmp{ "hml_script_overlay_test" };
    Tag* x = rt.tag("x", TagType::Int, 1);
    ReadPlc* plc = add_plc(rt);
    plc->map(x);
    plc->up(rt);
    int changes = 0;                                             // what the data log, MQTT, OPC UA ... would be told
    x->subscribe(SubGroup::DataLog, [&](Tag&, const Value&, const void*) { changes++; });
    json cfg = json::parse(R"json({ "items": [ { "name": "high", "tag": "x", "condition": "gt", "value": 50, "message": "x high" } ] })json");
    REQUIRE(alarms().load(&cfg, tmp.path().generic_string()) == 1);
    struct AlarmsDone { ~AlarmsDone() { alarms().clear(); } } alarms_done;
    lv_obj_t* s = ui().build_screen(json{ { "name", "w" }, { "children", json::parse(R"json([ { "type": "label", "bind": "x" } ])json") } }, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("w", "none"));
    rt.advance(50);
    lv_obj_t* label = lv_obj_get_child(s, 0);
    CHECK(std::string(lv_label_get_text(label)) == "1");

    REQUIRE(scripts().exec("tag.x = 80; if tag.x ~= 80 then error('not read back') end", "s"));
    rt.pump();
    rt.advance(50);
    CHECK(x->get_number() == 1);
    CHECK(std::string(lv_label_get_text(label)) == "1");
    CHECK_FALSE(alarms().active("high"));
    CHECK(changes == 0);
    plc->read(x, 80);                                            // the PLC took it: now everybody sees it
    rt.pump();
    rt.advance(50);
    CHECK(std::string(lv_label_get_text(label)) == "80");
    CHECK(alarms().active("high"));
    CHECK(changes == 1);
}
