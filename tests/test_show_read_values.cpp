// A PLC tag shows only what was read from the PLC (#483). A write of a tag its device reads goes to the device and does
// not change the tag; the tag changes at the next read. A tag the device does not read ("wo") and a tag of the HMI show
// what was written, as before.
#include <doctest.h>
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "script.hpp"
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

TEST_CASE("inc / toggle are computed from the value read: two presses before the next read write the same value (#483)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 5);
    Tag* b = rt.tag("b", TagType::Bool, 0);
    ReadPlc* plc = add_plc(rt);
    plc->map(n);
    plc->map(b);
    plc->up(rt);
    for(int i = 0; i < 2; i++) {
        ui().run_actions(json::parse(R"([ { "action": "inc", "tag": "n" }, { "action": "toggle", "tag": "b" } ])"));
        rt.pump();
    }
    REQUIRE(plc->queue.size() == 4);
    CHECK(plc->queue[0].second.num == 6);
    CHECK(plc->queue[1].second.num == 1);
    CHECK(plc->queue[2].second.num == 6);                        // (+1, not +2: the PLC was not read at 6 yet)
    CHECK(plc->queue[3].second.num == 1);                        // (toggled once: from the value read)
    plc->answer(Driver::WriteResult::Sent);
    plc->read(n, 6);
    plc->read(b, 1);
    rt.pump();
    ui().run_actions(json::parse(R"({ "action": "inc", "tag": "n" })"));
    rt.pump();
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].second.num == 7);                        // after the read: from 6
}

TEST_CASE("a script reads the value read: tag.x = 5 then tag.x in the same run is the old value for a PLC tag (#483)" * doctest::test_suite("functional suitability"))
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
    CHECK(seen_x->get_number() == 1);                            // the PLC's value: 5 is on its way
    CHECK(seen_local->get_number() == 5);                        // (a tag of the HMI: what was written)
    CHECK(x->get_number() == 1);
    CHECK(local->get_number() == 5);
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].second.num == 5);
}

TEST_CASE("one press of an action list: a later inc / dec / toggle of a PLC tag counts from what the list wrote before (#483)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* d = rt.tag("d", TagType::Int, 1);
    Tag* b = rt.tag("b", TagType::Bool, 0);
    ReadPlc* plc = add_plc(rt);
    plc->map(d);
    plc->map(b);
    plc->up(rt);
    // [set d=5, inc d]: 6 - not the value read + 1 (the set was lost: the tag keeps one command until it is handed on)
    ui().run_actions(json::parse(R"([ { "action": "set", "tag": "d", "value": 5 }, { "action": "inc", "tag": "d", "by": 1 },
                                      { "action": "toggle", "tag": "b" }, { "action": "toggle", "tag": "b" } ])"));
    rt.pump();
    REQUIRE(plc->queue.size() == 2);
    CHECK(plc->queue[0].first == d);
    CHECK(plc->queue[0].second.num == 6);
    CHECK(plc->queue[1].first == b);
    CHECK(plc->queue[1].second.num == 0);                        // (toggled twice: back to what was read)
    CHECK(d->get_number() == 1);                                 // (the tag shows what was read, until the next read)
    plc->answer(Driver::WriteResult::Sent);
    // the next press, before the read: from the value read again (#489), not from what the last press wrote
    ui().run_actions(json::parse(R"([ { "action": "inc", "tag": "d", "by": 1 }, { "action": "dec", "tag": "d", "by": 3 } ])"));
    rt.pump();
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].second.num == -1);                       // 1 + 1 - 3
}
