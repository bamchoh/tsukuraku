// "bind": { "x" / "y" / "rotation" }: the place or the turn of a widget by a tag value (#689).
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "ui.hpp"
#include <cmath>
#include <limits>

using namespace hml;
using hmltest::Runtime;

namespace {

lv_obj_t* show_one(const std::string& widget)
{
    static int n = 0;
    const std::string name = "bp" + std::to_string(++n);
    lv_obj_t* s = ui().build_screen(json::parse("{ \"name\": \"" + name + "\", \"style\": { \"pad\": 0 }, \"children\": [ " + widget + " ] }"), "");
    REQUIRE(s);
    REQUIRE(ui().show_screen(name, "none"));
    return lv_obj_get_child(s, 0);
}

} // namespace

TEST_CASE("bind x / y: the widget goes to tag * scale + offset; no number leaves it where it is")
{
    Runtime rt;
    Tag* pos = rt.tag("pos", TagType::Float, 10, 0, 100);
    Tag* lift = rt.tag("lift", TagType::Int, 0, 0, 100);
    lv_obj_t* o = show_one(R"({ "type": "panel", "x": 5, "y": 7, "w": 20, "h": 20,
        "bind": { "x": { "tag": "pos", "scale": 2, "offset": 20 }, "y": "lift" } })");
    rt.advance(20);
    CHECK(lv_obj_get_x(o) == 40);
    CHECK(lv_obj_get_y(o) == 0);
    pos->set(Value::number(50.4), nullptr);
    lift->set(Value::number(30), nullptr);
    rt.advance(20);
    CHECK(lv_obj_get_x(o) == 121);
    CHECK(lv_obj_get_y(o) == 30);
    pos->set(Value::number(std::numeric_limits<double>::quiet_NaN()), nullptr);
    rt.advance(20);
    CHECK(lv_obj_get_x(o) == 121);
}

TEST_CASE("bind rotation: degrees round the pivot (else the centre); an image turns by its own rotation")
{
    Runtime rt;
    Tag* open = rt.tag("open", TagType::Float, 0, 0, 100);
    lv_obj_t* o = show_one(R"({ "type": "shape", "x": 0, "y": 0, "w": 40, "h": 10, "fill": "#ff0000",
        "pivot_x": 0, "bind": { "rotation": { "tag": "open", "scale": 0.9 } } })");
    rt.advance(20);
    CHECK(lv_obj_get_style_transform_rotation(o, LV_PART_MAIN) == 0);
    CHECK(lv_obj_get_style_transform_pivot_x(o, LV_PART_MAIN) == 0);
    CHECK(lv_obj_get_style_transform_pivot_y(o, LV_PART_MAIN) == lv_pct(50));
    open->set(Value::number(100), nullptr);
    rt.advance(20);
    CHECK(lv_obj_get_style_transform_rotation(o, LV_PART_MAIN) == 900);
    open->set(Value::number(500), nullptr);          // 450 degrees: the same turn as 90
    rt.advance(20);
    CHECK(lv_obj_get_style_transform_rotation(o, LV_PART_MAIN) == 900);

    Tag* dir = rt.tag("dir", TagType::Int, 45, -360, 360);
    lv_obj_t* img = show_one(R"({ "type": "image", "src": "A:nothing.png", "bind": { "rotation": "dir" } })");
    rt.advance(20);
    CHECK(lv_image_get_rotation(img) == 450);
    dir->set(Value::number(-30), nullptr);
    rt.advance(20);
    CHECK(lv_image_get_rotation(img) == 3300);      // (LVGL keeps an image's turn in 0 .. 360)
}
