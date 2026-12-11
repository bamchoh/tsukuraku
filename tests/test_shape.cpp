// Shape widgets drawn by ThorVG (issue #542).
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "shape_view.hpp"
#include "ui_internal.hpp"
#include "ui.hpp"
#include <cmath>
#include <limits>

TEST_CASE("shape: ThorVG is built in")
{
    CHECK(LV_USE_VECTOR_GRAPHIC == 1);
    CHECK(LV_USE_THORVG == 1);
    lv_vector_path_t* p = lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
    REQUIRE(p != nullptr);
    lv_vector_path_delete(p);
}

using namespace hml;
using hmltest::color_near;
using hmltest::pixel;
using hmltest::Runtime;

namespace {

lv_obj_t* show(const std::string& widgets)
{
    static int n = 0;
    const std::string name = "sh" + std::to_string(++n);
    lv_obj_t* s = ui().build_screen(json::parse("{ \"name\": \"" + name + "\", \"style\": { \"pad\": 0, \"bg_color\": \"#ffffff\" }, \"children\": [ " + widgets + " ] }"), "");
    REQUIRE(s);
    REQUIRE(ui().show_screen(name, "none"));
    return s;
}
lv_obj_t* first(lv_obj_t* s) { return lv_obj_get_child(s, 0); }

constexpr uint32_t RED = 0xff0000, GREEN = 0x00ff00, BLUE = 0x0000ff, WHITE = 0xffffff;

bool dark(lv_color32_t c) { return c.red < 100 && c.green < 100 && c.blue < 100; }

} // namespace

TEST_CASE("shape: a rect fills inside, the stroke sits on the edge")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 10, "y": 10, "w": 60, "h": 40, "fill": "#ff0000", "stroke": "#0000ff", "stroke_width": 4 })");
    CHECK(color_near(pixel(s, 40, 30), RED));
    CHECK(color_near(pixel(s, 11, 30), BLUE));
    CHECK(color_near(pixel(s, 5, 30), WHITE));
}

TEST_CASE("shape: fill level 40 % fills the bottom only")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00", "value": 40 })");
    CHECK(color_near(pixel(s, 50, 90), RED));
    CHECK(color_near(pixel(s, 50, 30), GREEN));
    s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00", "value": 40, "stroke": "#0000ff", "stroke_width": 4 })");
    CHECK(color_near(pixel(s, 50, 1), BLUE));
    CHECK(color_near(pixel(s, 50, 90), RED));
    CHECK(color_near(pixel(s, 50, 30), GREEN));
}

TEST_CASE("shape: ellipse corners stay empty")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "ellipse", "x": 0, "y": 0, "w": 100, "h": 60, "fill": "#ff0000" })");
    CHECK(color_near(pixel(s, 50, 30), RED));
    CHECK(color_near(pixel(s, 2, 2), WHITE));
}

TEST_CASE("shape: polygon fill level counts its own bounding box")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "polygon", "w": 200, "h": 200, "points": [[50,50],[150,50],[150,150],[50,150]],
        "fill": "#ff0000", "empty_fill": "#00ff00", "value": 50 })");
    CHECK(color_near(pixel(s, 100, 140), RED));
    CHECK(color_near(pixel(s, 100, 60), GREEN));
}

TEST_CASE("shape: dashes along a diagonal have gaps")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "polygon", "points": [[10,10],[110,110],[10,110]], "stroke": "#000000", "stroke_width": 2,
        "stroke_dasharray": [10, 10] })");
    int dark_n = 0, light_n = 0;
    for(int i = 12; i <= 100; i++) {
        const lv_color32_t c = pixel(s, i, i);
        if(dark(c)) dark_n++;
        else if(color_near(c, WHITE)) light_n++;
    }
    CHECK(dark_n > 0);
    CHECK(light_n > 0);
}

TEST_CASE("shape: an odd dash list repeats")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 10, "y": 10, "w": 200, "h": 40, "stroke": "#000000", "stroke_width": 2, "stroke_dasharray": [10] })");
    int dark_n = 0, light_n = 0;
    for(int x = 20; x < 200; x++) {
        const lv_color32_t c = pixel(s, x, 11);
        if(dark(c)) dark_n++;
        else if(color_near(c, WHITE)) light_n++;
    }
    CHECK(dark_n > 20);
    CHECK(light_n > 20);
}

TEST_CASE("shape: defaults draw a visible outline")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "w": 40, "h": 40 })");
    CHECK_FALSE(color_near(pixel(s, 0, 20), WHITE));
    CHECK(color_near(pixel(s, 20, 20), WHITE));     // fill defaults to none
}

TEST_CASE("shape: a polygon with points left of the box does not crash and strokes inside the screen")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "polygon", "points": [[-10,0],[30,0],[30,30]], "stroke": "#000000", "stroke_width": 6 })");
    bool found = false;
    for(int x = 0; x < 6 && !found; x++)
        for(int y = 0; y < 6 && !found; y++) found = dark(pixel(s, x, y));
    CHECK(found);
}

TEST_CASE("shape: a stroke wider than the rect builds and renders")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 10, "y": 10, "w": 20, "h": 20, "stroke": "#000000", "stroke_width": 40 })");
    CHECK(color_near(pixel(s, 15, 15), WHITE));      // no room for the outline: nothing is drawn
    CHECK(first(s) != nullptr);
}

TEST_CASE("shape: points past the box are drawn, and cut by a panel parent")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "polygon", "w": 50, "h": 50, "points": [[0,0],[150,0],[150,50],[0,50]], "fill": "#ff0000" })");
    CHECK(color_near(pixel(s, 120, 25), RED));
    s = show(R"({ "type": "panel", "x": 0, "y": 0, "w": 100, "h": 100, "children": [
        { "type": "shape", "shape": "polygon", "w": 50, "h": 50, "points": [[0,0],[150,0],[150,50],[0,50]], "fill": "#ff0000" } ] })");
    CHECK(color_near(pixel(s, 120, 25), WHITE));
}

TEST_CASE("shape: a miter corner is not cut")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "polygon", "x": 20, "y": 20, "points": [[0,9],[100,45],[0,81]], "stroke": "#000000", "stroke_width": 6 })");
    CHECK(dark(pixel(s, 126, 65)));
}

TEST_CASE("shape: min equal to max builds; the value decides empty or full")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "min": 50, "max": 50, "value": 40 })");
    CHECK(color_near(pixel(s, 50, 50), WHITE));
    s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "min": 50, "max": 50, "value": 60 })");
    CHECK(color_near(pixel(s, 50, 50), RED));
}

TEST_CASE("shape: the setters change what is drawn, and nullopt goes back to the JSON")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00" })");
    lv_obj_t* o = first(s);
    CHECK(is_vector_shape(o));
    CHECK(shape_fills(o));
    CHECK(color_near(pixel(s, 50, 50), RED));
    shape_set_value(o, 0);
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    shape_set_value(o, std::numeric_limits<double>::quiet_NaN());
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    shape_set_value(o, 100);
    shape_set_fill(o, lv_color_hex(0x0000ff));
    CHECK(color_near(pixel(s, 50, 50), BLUE));
    shape_set_fill(o, std::nullopt);
    CHECK(color_near(pixel(s, 50, 50), RED));
    shape_set_stroke(o, lv_color_hex(0x00ff00));
    CHECK(color_near(pixel(s, 0, 50), GREEN));
    lv_obj_t* other = lv_obj_create(s);
    CHECK_FALSE(is_vector_shape(other));
}

TEST_CASE("shape: no fill and no empty_fill does not fill")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "w": 40, "h": 40 })");
    CHECK_FALSE(shape_fills(first(s)));
}

TEST_CASE("shape: at full level a dashed rect is filled up to the stroke centre line")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 10, "y": 10, "w": 100, "h": 40, "fill": "#ff0000", "stroke": "#000000", "stroke_width": 8,
        "stroke_dasharray": [4, 20] })");
    int red = 0;
    for(int x = 20; x < 100; x++) if(color_near(pixel(s, x, 10 + 4), RED)) red++;     // the row of the centre line: gaps are filled
    CHECK(red > 40);
}

TEST_CASE("shape: an infinite value is full, minus infinity empty")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000" })");
    shape_set_value(first(s), std::numeric_limits<double>::infinity());
    CHECK(color_near(pixel(s, 50, 50), RED));
    shape_set_value(first(s), -std::numeric_limits<double>::infinity());
    CHECK(color_near(pixel(s, 50, 50), WHITE));
}

TEST_CASE("shape: bind value moves the fill level")
{
    Runtime rt;
    Tag* lvl = rt.tag("lvl", TagType::Float, 20, 0, 100);
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00", "bind": "lvl" })");
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    lvl->set(Value::number(80), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 50), RED));
    // no number is empty, a huge one is full; neither crashes
    lvl->set(Value::number(std::numeric_limits<double>::quiet_NaN()), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    lvl->set(Value::number(1e9), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 50), RED));
}

TEST_CASE("shape: bind fill / stroke by a map")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ffffff", "stroke_width": 4,
        "bind": { "fill": { "tag": "st", "map": { "1": "#00ff00", "default": "#ff0000" } },
                  "stroke": { "tag": "st", "map": { "1": "#0000ff", "default": "#00ff00" } } } })");
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    CHECK(color_near(pixel(s, 50, 1), BLUE));
    st->set(Value::number(7), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 50), RED));
    CHECK(color_near(pixel(s, 50, 1), GREEN));
}

TEST_CASE("shape: a map without default gives the own colour back")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#0000ff",
        "bind": { "fill": { "tag": "st", "map": { "1": "#00ff00" } } } })");
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    st->set(Value::number(7), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 50), BLUE));
}

TEST_CASE("shape: a stale filled shape is veiled grey, a stale line-like shape is faint")
{
    Runtime rt;
    rt.tag("v", TagType::Int, 100)->set_device_driver("plc");   // (a device tag: the binding shows when it is stale)
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "bind": "v" })");
    lv_obj_t* o = first(s);
    const lv_color32_t live = pixel(s, 50, 50);
    ui_detail::set_stale(o, true);
    rt.advance(50);
    const lv_color32_t veiled = pixel(s, 50, 50);
    // the stale veil: 0x808080 over the fill at 30 % (kStaleGrey, kStaleVeil in ui_binding.cpp)
    const lv_color_t want = lv_color_mix(lv_color_hex(0x808080), lv_color_hex(RED), LV_OPA_30);
    CHECK(color_near(veiled, lv_color_to_u32(want) & 0xFFFFFF, 6));
    CHECK_FALSE(color_near(live, lv_color_to_u32(want) & 0xFFFFFF, 6));
    ui_detail::set_stale(o, false);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 50), RED));

    s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "stroke": "#000000", "stroke_width": 4, "bind": "v" })");
    o = first(s);
    const lv_color32_t line = pixel(s, 50, 1);
    ui_detail::set_stale(o, true);
    rt.advance(50);
    CHECK(pixel(s, 50, 1).red > line.red);         // lighter than live
}

TEST_CASE("shape: a disabled shape fades by style_disabled")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "style_disabled": { "opa": 80 } })");
    lv_obj_t* o = first(s);
    CHECK(color_near(pixel(s, 50, 50), RED));
    lv_obj_add_state(o, LV_STATE_DISABLED);
    rt.advance(400);
    const lv_color32_t c = pixel(s, 50, 50);
    const uint8_t g = c.green;
    CHECK(g > 40);      // 80 % red over white: about 51 (the built-in disabled opa of 40 % would give about 153)
    CHECK(g < 65);
    lv_obj_remove_state(o, LV_STATE_DISABLED);
    rt.advance(400);
    CHECK(color_near(pixel(s, 50, 50), RED));
}

TEST_CASE("shape: style.opa fades the fill")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "style": { "opa": 50 } })");
    const lv_color32_t c = pixel(s, 50, 50);
    const uint8_t r = c.red, g = c.green, b = c.blue;
    CHECK(r > 240);
    CHECK(g > 100);
    CHECK(g < 160);
    CHECK(b > 100);
    CHECK(b < 160);
    s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "stroke": "#ff0000", "stroke_width": 10, "style": { "opa": 50 } })");
    const lv_color32_t e = pixel(s, 50, 2);
    const uint8_t eg = e.green;
    CHECK(eg > 100);
    CHECK(eg < 160);
}
