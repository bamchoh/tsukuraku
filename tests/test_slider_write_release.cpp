// A slider / an arc moved by a finger writes the value it is let go at, not every value it passes (#721).
#include <doctest.h>
#include "driver.hpp"
#include "keypad_helpers.hpp"
#include "lvgl_fixture.hpp"
#include "script.hpp"
#include "ui.hpp"
#include "write_tag.hpp"

#include <memory>
#include <vector>

using namespace hml;
using hmltest::Runtime;
using kptest::Finger;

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
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) writes.push_back(v.as_number()); }, true);
    }
    void up(Runtime& rt) { link_set(true); link_polled(); for(int i = 0; i < 3; i++) rt.pump(); }
    std::vector<double> writes;                  // the values that went to the device, in order
};

struct Done {
    ~Done() { scripts().clear(); ui().unload_all(); write_notices_clear(); drivers().stop_all(); }
};

Plc* add_plc(Runtime& rt)
{
    auto p = std::make_unique<Plc>();
    Plc* raw = p.get();
    raw->set_name("plc");
    drivers().add(std::move(p));
    raw->up(rt);
    return raw;
}

lv_obj_t* screen_with(Runtime& rt, const char* widget)
{
    lv_obj_t* s = ui().build_screen(json{ { "name", "w" }, { "children", json::array({ json::parse(widget) }) } }, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("w", "none"));
    rt.advance(50);
    return lv_obj_get_child(s, 0);
}

// drags the finger from (x0, y) to (x1, y) in steps of 20 px
void drag(Finger& f, Runtime& rt, int32_t x0, int32_t x1, int32_t y)
{
    f.press(x0, y, rt);
    for(int32_t x = x0; x0 < x1 ? x <= x1 : x >= x1; x += x0 < x1 ? 20 : -20) { f.point = { x, y }; rt.advance(30, 10); }
    f.point = { x1, y };
    rt.advance(30, 10);
}

} // namespace

TEST_CASE("slider: a drag writes once, the value it is let go at; while held nothing goes out (#721)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Finger f;
    Tag* sp = rt.tag("sp", TagType::Int, 0, 0, 100);
    Plc* plc = add_plc(rt);
    plc->map(sp);
    lv_obj_t* slider = screen_with(rt, R"({ "type": "slider", "x": 20, "y": 100, "w": 280, "h": 20, "min": 0, "max": 100, "bind": "sp" })");
    drag(f, rt, 25, 160, 110);
    rt.pump();
    CHECK(plc->writes.empty());                                  // held: nothing written yet
    const int32_t at = lv_slider_get_value(slider);
    CHECK(at > 30);
    f.release(rt);
    rt.pump();
    REQUIRE(plc->writes.size() == 1);
    CHECK(plc->writes[0] == at);
}

TEST_CASE("slider: \"write_on\": \"change\" writes while it is dragged, as before (#721)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Finger f;
    Tag* sp = rt.tag("sp", TagType::Int, 0, 0, 100);
    Plc* plc = add_plc(rt);
    plc->map(sp);
    screen_with(rt, R"({ "type": "slider", "x": 20, "y": 100, "w": 280, "h": 20, "min": 0, "max": 100, "write_on": "change", "bind": "sp" })");
    drag(f, rt, 25, 160, 110);
    rt.pump();
    CHECK(plc->writes.size() > 2);                               // the values on the way, while held
    f.release(rt);
}

TEST_CASE("slider: a step of a key (no finger) is written at once (#721)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* sp = rt.tag("sp", TagType::Int, 0, 0, 100);
    Plc* plc = add_plc(rt);
    plc->map(sp);
    lv_obj_t* slider = screen_with(rt, R"({ "type": "slider", "x": 20, "y": 100, "w": 280, "h": 20, "min": 0, "max": 100, "bind": "sp" })");
    lv_slider_set_value(slider, 7, LV_ANIM_OFF);
    lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, nullptr);  // (as a key or an encoder does: no pointer)
    rt.pump();
    REQUIRE(plc->writes.size() == 1);
    CHECK(plc->writes[0] == 7);
}

TEST_CASE("slider: taken off the screen while held - nothing is written (#721)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Finger f;
    Tag* sp = rt.tag("sp", TagType::Int, 0, 0, 100);
    Plc* plc = add_plc(rt);
    plc->map(sp);
    screen_with(rt, R"({ "type": "slider", "x": 20, "y": 100, "w": 280, "h": 20, "min": 0, "max": 100, "bind": "sp" })");
    drag(f, rt, 25, 160, 110);
    ui().unload_all();
    f.release(rt);
    rt.pump();
    CHECK(plc->writes.empty());
    CHECK(sp->get_number() == 0);
}

TEST_CASE("arc: a tap goes where it is touched and writes that value once - not 4, 8, 12, 16 (#721)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Finger f;
    Tag* sp = rt.tag("sp", TagType::Int, 0, 0, 100);
    Plc* plc = add_plc(rt);
    plc->map(sp);
    // 0..100 from 135 to 45 degrees: the top of the arc is 50
    lv_obj_t* arc = screen_with(rt, R"({ "type": "arc", "x": 60, "y": 20, "w": 200, "h": 200, "min": 0, "max": 100, "bind": "sp" })");
    f.press(160, 28, rt);
    f.release(rt);
    rt.pump();
    REQUIRE(plc->writes.size() == 1);
    CHECK(plc->writes[0] == doctest::Approx(50).epsilon(0.06));
    CHECK(lv_arc_get_value(arc) == static_cast<int32_t>(plc->writes[0]));
}
