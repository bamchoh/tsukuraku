// The scripted clicks of hml_runtime --click (script_pointer.hpp): every click is a press and a release that LVGL
// reads, also when the main loop stalls between two clicks (a compare run lost the second of two clicks that way).
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "script_pointer.hpp"
#include "ui.hpp"

using namespace hml;
using hmltest::Lvgl;
using hmltest::Runtime;

namespace {
json two_buttons()
{
    return json::parse(R"json({ "name": "s", "children": [
        { "type": "button", "x": 20, "y": 20, "w": 120, "h": 60, "text": "A",
          "on_click": { "action": "set", "tag": "a", "value": 11 } },
        { "type": "button", "x": 200, "y": 20, "w": 120, "h": 60, "text": "B",
          "on_click": { "action": "set", "tag": "b", "value": 22 } } ] })json");
}
} // namespace

TEST_SUITE("reliability") {
TEST_CASE("--click: two clicks are two clicks also when the main loop stalls between them")
{
    Runtime rt;
    Tag* a = rt.tag("a", TagType::Int, 0);
    Tag* b = rt.tag("b", TagType::Int, 0);
    REQUIRE(ui().build_screen(two_buttons(), ""));
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);

    ScriptPointer clicks;
    clicks.add(ScriptClick{ 80, 50, 100 });
    clicks.add(ScriptClick{ 260, 50, 400 });
    lv_indev_t* indev = clicks.create(&lv_tick_get);   // (the test's clock)
    clicks.set_start(Lvgl::get().tick);

    rt.advance(110);          // A pressed, read once
    rt.advance(600, 600);     // the loop stalls past the time of B: A read pressed the second time
    rt.advance(400);          // then the loop runs again
    CHECK(a->get_number() == 11);
    CHECK(b->get_number() == 22);
    lv_indev_delete(indev);
}

TEST_CASE("--click: each click is read pressed and then read released, before the next one")
{
    ScriptPointer clicks;
    clicks.add(ScriptClick{ 1, 2, 100 });
    clicks.add(ScriptClick{ 3, 4, 200 });
    clicks.set_start(1000);
    auto at = [&](uint32_t ms) { lv_indev_data_t d{}; clicks.read(1000 + ms, &d); return d; };

    CHECK(at(50).state == LV_INDEV_STATE_RELEASED);
    // one read, then nothing until long after both times
    lv_indev_data_t d = at(100);
    CHECK((d.state == LV_INDEV_STATE_PRESSED && d.point.x == 1));
    d = at(900);
    CHECK((d.state == LV_INDEV_STATE_PRESSED && d.point.x == 1));   // read twice
    d = at(901);
    CHECK((d.state == LV_INDEV_STATE_RELEASED && d.point.x == 1));  // released where it was pressed
    d = at(902);
    CHECK((d.state == LV_INDEV_STATE_PRESSED && d.point.x == 3));
    d = at(903);
    CHECK((d.state == LV_INDEV_STATE_PRESSED && d.point.x == 3));
    CHECK(at(904).state == LV_INDEV_STATE_RELEASED);                // B held its 80 ms long ago
    CHECK(at(2000).state == LV_INDEV_STATE_RELEASED);
}
}
