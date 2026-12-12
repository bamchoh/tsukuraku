// Shape widgets drawn by ThorVG (issue #542).
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "temp_dir.hpp"
#include <fstream>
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

// What the display is asked to redraw from now on (LV_EVENT_INVALIDATE_AREA), until it goes out of scope. A snapshot
// draws everything, so it alone hides a change that forgot to invalidate: this is what shows a stale picture on a panel.
struct Asked {
    std::vector<lv_area_t> areas;
    Asked() { lv_refr_now(nullptr); lv_display_add_event_cb(lv_display_get_default(), rec, LV_EVENT_INVALIDATE_AREA, this); }
    ~Asked() { stop(); }
    void stop() { lv_display_remove_event_cb_with_user_data(lv_display_get_default(), rec, this); }
    static void rec(lv_event_t* e) { static_cast<Asked*>(lv_event_get_user_data(e))->areas.push_back(*static_cast<lv_area_t*>(lv_event_get_param(e))); }
    bool covered(int32_t x, int32_t y) const
    {
        for(const lv_area_t& a : areas) if(x >= a.x1 && x <= a.x2 && y >= a.y1 && y <= a.y2) return true;
        return false;
    }
    // every corner and the centre of x1,y1 .. x2,y2 (screen coordinates)
    bool covered(int32_t x1, int32_t y1, int32_t x2, int32_t y2) const
    {
        return covered(x1, y1) && covered(x2, y1) && covered(x1, y2) && covered(x2, y2) && covered((x1 + x2) / 2, (y1 + y2) / 2);
    }
};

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

TEST_CASE("image: an SVG file is drawn as vectors, at its own size or zoomed (#690)")
{
    Runtime rt;
    hmltest::TempDir dir("hml_svg");
    {
        std::ofstream f(dir.path() / "box.svg", std::ios::binary);
        f << R"(<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20"><rect x="0" y="0" width="20" height="20" fill="#ff0000"/>)"
             R"(<rect x="20" y="0" width="20" height="20" fill="#0000ff"/></svg>)";
    }
    const std::string base = dir.path().generic_u8string();
    static int n = 0;
    const std::string name = "svg" + std::to_string(++n);
    lv_obj_t* s = ui().build_screen(json::parse("{ \"name\": \"" + name + "\", \"style\": { \"pad\": 0, \"bg_color\": \"#ffffff\" }, \"children\": ["
        R"({ "type": "image", "x": 0, "y": 0, "src": "box.svg" }, { "type": "image", "x": 0, "y": 40, "src": "box.svg", "zoom": 2 } ] })"), base);
    REQUIRE(s);
    REQUIRE(ui().show_screen(name, "none"));
    lv_obj_t* img = lv_obj_get_child(s, 0);
    lv_obj_update_layout(img);
    CHECK(lv_obj_get_width(img) == 40);
    CHECK(color_near(pixel(s, 10, 10), RED));
    CHECK(color_near(pixel(s, 30, 10), BLUE));
    CHECK(color_near(pixel(s, 50, 10), WHITE));
}

TEST_CASE("shape: fill_from top / left / right fills from that side (#687)")
{
    Runtime rt;
    const char* base = R"("type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00", "value": 30)";
    lv_obj_t* s = show(std::string("{ ") + base + R"(, "fill_from": "top" })");
    CHECK(color_near(pixel(s, 50, 10), RED));
    CHECK(color_near(pixel(s, 50, 90), GREEN));
    s = show(std::string("{ ") + base + R"(, "fill_from": "left" })");
    CHECK(color_near(pixel(s, 10, 50), RED));
    CHECK(color_near(pixel(s, 40, 50), GREEN));
    CHECK(color_near(pixel(s, 90, 50), GREEN));
    s = show(std::string("{ ") + base + R"(, "fill_from": "right" })");
    CHECK(color_near(pixel(s, 90, 50), RED));
    CHECK(color_near(pixel(s, 60, 50), GREEN));
    CHECK(color_near(pixel(s, 10, 50), GREEN));
    // a polygon: across the box of its points (x 50 .. 150), full and empty reach its edges
    s = show(R"({ "type": "shape", "shape": "polygon", "w": 200, "h": 200, "points": [[50,50],[150,50],[150,150],[50,150]],
        "fill": "#ff0000", "empty_fill": "#00ff00", "value": 50, "fill_from": "left" })");
    CHECK(color_near(pixel(s, 60, 100), RED));
    CHECK(color_near(pixel(s, 140, 100), GREEN));
    s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00", "value": 100, "fill_from": "right" })");
    CHECK(color_near(pixel(s, 2, 50), RED));
    s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00", "value": 0, "fill_from": "top" })");
    CHECK(color_near(pixel(s, 50, 2), GREEN));
}

TEST_CASE("shape: a pie is the slice from start_angle to end_angle, clockwise; its level shares the sweep (#688)")
{
    Runtime rt;
    // a quarter: from the right (0) to the bottom (90)
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "pie", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "stroke": "none",
        "start_angle": 0, "end_angle": 90 })");
    CHECK(color_near(pixel(s, 75, 75), RED));
    CHECK(color_near(pixel(s, 25, 75), WHITE));
    CHECK(color_near(pixel(s, 75, 25), WHITE));
    CHECK(color_near(pixel(s, 25, 25), WHITE));
    // the default (270 and 270): the whole, from the top; at 25 % the top right quarter is the fill, the rest empty_fill
    s = show(R"({ "type": "shape", "shape": "pie", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#ff0000", "empty_fill": "#00ff00",
        "stroke": "none", "value": 25 })");
    CHECK(color_near(pixel(s, 75, 25), RED));
    CHECK(color_near(pixel(s, 75, 75), GREEN));
    CHECK(color_near(pixel(s, 25, 25), GREEN));
    CHECK(color_near(pixel(s, 2, 2), WHITE));          // (outside the ellipse)
    // across 0: from 300 to 60 is the right side; a box that is not square stretches it
    s = show(R"({ "type": "shape", "shape": "pie", "x": 0, "y": 0, "w": 200, "h": 100, "fill": "#ff0000", "stroke": "none",
        "start_angle": 300, "end_angle": 60 })");
    CHECK(color_near(pixel(s, 170, 50), RED));
    CHECK(color_near(pixel(s, 30, 50), WHITE));
    // a stroke draws the outline of the slice, with its sides to the centre
    s = show(R"({ "type": "shape", "shape": "pie", "x": 0, "y": 0, "w": 100, "h": 100, "stroke": "#0000ff", "stroke_width": 4,
        "start_angle": 0, "end_angle": 90 })");
    CHECK(color_near(pixel(s, 75, 50), BLUE));
    CHECK(color_near(pixel(s, 50, 75), BLUE));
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

TEST_CASE("line: horizontal line sits where lv_line put it")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "x": 10, "y": 50, "points": [[0,0],[100,0]], "stroke": "#000000", "stroke_width": 4 })");
    CHECK(dark(pixel(s, 50, 51)));
    CHECK(dark(pixel(s, 50, 48)));
    CHECK_FALSE(dark(pixel(s, 50, 58)));
    CHECK_FALSE(dark(pixel(s, 5, 50)));
    CHECK_FALSE(dark(pixel(s, 115, 50)));
}

TEST_CASE("line: dashed diagonal has gaps")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "points": [[0,0],[100,100]], "stroke": "#000000", "stroke_width": 4, "stroke_dasharray": [10, 10] })");
    int on = 0, off = 0;
    for(int t = 5; t < 95; t++) (dark(pixel(s, t, t)) ? on : off)++;
    CHECK(on > 20);
    CHECK(off > 20);
    s = show(R"({ "type": "line", "points": [[0,0],[100,100]], "stroke": "#000000", "stroke_width": 4 })");
    off = 0;
    for(int t = 5; t < 95; t++) if(!dark(pixel(s, t, t))) off++;
    CHECK(off == 0);
}

TEST_CASE("line: an arrow at the end")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "points": [[10,100],[110,100]], "stroke": "#000000", "stroke_width": 2, "marker_end": "arrow" })");
    CHECK(dark(pixel(s, 105, 100)));
    CHECK(dark(pixel(s, 103, 98)));         // (the head is wider than the line: 8 x 6 px at width 2)
    CHECK(dark(pixel(s, 103, 101)));
    CHECK_FALSE(dark(pixel(s, 120, 100)));
    CHECK_FALSE(dark(pixel(s, 60, 98)));
    // at the start
    s = show(R"({ "type": "line", "points": [[20,100],[120,100]], "stroke": "#000000", "stroke_width": 2, "marker_start": "arrow" })");
    CHECK(dark(pixel(s, 25, 100)));
    CHECK(dark(pixel(s, 27, 98)));
    CHECK_FALSE(dark(pixel(s, 10, 100)));
    CHECK_FALSE(dark(pixel(s, 70, 98)));
}

TEST_CASE("line: an arrow on a line that ends in a zero-length segment")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "points": [[10,10],[100,10],[100,10]], "stroke": "#000000", "stroke_width": 2, "marker_end": "arrow" })");
    CHECK(dark(pixel(s, 95, 10)));
    CHECK(dark(pixel(s, 94, 8)));          // (the head: 8 x 6 px, its base at x = 92, its tip at x = 100)
    CHECK_FALSE(dark(pixel(s, 94, 5)));
    CHECK_FALSE(dark(pixel(s, 104, 10)));
    // all points equal: nothing to point along, no crash
    s = show(R"({ "type": "line", "points": [[10,10],[10,10]], "stroke": "#000000", "marker_end": "arrow", "marker_start": "arrow" })");
    CHECK(s != nullptr);
}

TEST_CASE("line: a short segment with an arrow at both ends keeps both heads")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "points": [[50,50],[56,50]], "stroke": "#000000", "stroke_width": 2, "marker_start": "arrow", "marker_end": "arrow" })");
    // 6 px long, heads of 8 x 6 px: the end head points right (base x = 48), the start head left (base x = 58)
    CHECK(dark(pixel(s, 49, 48)));          // (only the end head reaches here)
    CHECK(dark(pixel(s, 57, 48)));          // (only the start head reaches here)
}

TEST_CASE("shape: \"none\" in a fill / stroke map paints nothing, as the fill / stroke key does")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    lv_obj_t* s = show(R"({ "type": "shape", "x": 0, "y": 0, "w": 100, "h": 100, "fill": "#0000ff", "stroke": "#00ff00", "stroke_width": 4,
        "bind": { "fill": { "tag": "st", "map": { "1": "none" } }, "stroke": { "tag": "st", "map": { "1": "none" } } } })");
    CHECK(color_near(pixel(s, 50, 50), WHITE));
    CHECK(color_near(pixel(s, 50, 1), WHITE));
    CHECK_FALSE(shape_fills(first(s)));
    st->set(Value::number(7), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 50), BLUE));
    CHECK(color_near(pixel(s, 50, 1), GREEN));
}

TEST_CASE("line: \"none\" as the map's default hides the line")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 20, "points": [[0,0],[100,0]], "stroke": "#ff0000", "stroke_width": 6,
        "bind": { "stroke": { "tag": "st", "map": { "1": "#00ff00", "default": "none" } } } })");
    CHECK(color_near(pixel(s, 50, 20), GREEN));
    st->set(Value::number(7), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 20), WHITE));
}

TEST_CASE("line: bind stroke by a map")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 20, "points": [[0,0],[100,0]], "stroke_width": 6,
        "bind": { "stroke": { "tag": "st", "map": { "1": "#00ff00", "default": "#ff0000" } } } })");
    CHECK(color_near(pixel(s, 50, 20), GREEN));
    st->set(Value::number(7), nullptr);
    rt.advance(50);
    CHECK(color_near(pixel(s, 50, 20), RED));
}

TEST_CASE("line: a stroke that goes away asks to redraw where it was, outside the box too")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    // no h: the box is 1 px high, the 20 px stroke reaches 10 px above and below it
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 50, "points": [[0,0],[100,0]], "stroke": "none", "stroke_width": 20,
        "stroke_linejoin": "round", "bind": { "stroke": { "tag": "st", "map": { "1": "#ff0000" } } } })");
    CHECK(color_near(pixel(s, 50, 44), RED));
    Asked asked;
    st->set(Value::number(7), nullptr);            // not in the map: back to "stroke": "none"
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(50, 41));
    CHECK(asked.covered(50, 59));
    CHECK(color_near(pixel(s, 50, 44), WHITE));
}

TEST_CASE("line: a stale line is faint")
{
    Runtime rt;
    rt.tag("v", TagType::Int, 100)->set_device_driver("plc");
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 20, "points": [[0,0],[100,0]], "stroke": "#000000", "stroke_width": 6, "bind": "v" })");
    lv_obj_t* o = first(s);
    const lv_color32_t live = pixel(s, 50, 20);
    CHECK(dark(live));
    ui_detail::set_stale(o, true);
    rt.advance(50);
    CHECK(pixel(s, 50, 20).red > live.red + 40);         // lighter than live
    ui_detail::set_stale(o, false);
    rt.advance(50);
    CHECK(dark(pixel(s, 50, 20)));
}

TEST_CASE("line: a disabled line fades by style_disabled, the arrow head too")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "points": [[10,50],[200,50]], "stroke": "#ff0000", "stroke_width": 10,
                           "marker_end": "arrow", "style_disabled": { "opa": 80 } })");
    lv_obj_t* o = first(s);
    CHECK(color_near(pixel(s, 100, 50), RED));      // the line
    CHECK(color_near(pixel(s, 190, 50), RED));      // the arrow head (base at x 170)
    lv_obj_add_state(o, LV_STATE_DISABLED);
    rt.advance(400);
    for(const int x : { 100, 190 }) {
        const uint8_t g = pixel(s, x, 50).green;
        CHECK(g > 40);      // 80 % red over white: about 51 (the built-in disabled opa of 40 % would give about 153)
        CHECK(g < 65);
    }
    lv_obj_remove_state(o, LV_STATE_DISABLED);
    rt.advance(400);
    CHECK(color_near(pixel(s, 100, 50), RED));
    CHECK(color_near(pixel(s, 190, 50), RED));
}

TEST_CASE("line: round cap reaches past the end, butt does not")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "points": [[20,50],[100,50]], "stroke": "#000000", "stroke_width": 10, "stroke_linecap": "round" })");
    CHECK(dark(pixel(s, 17, 50)));
    s = show(R"({ "type": "line", "points": [[20,50],[100,50]], "stroke": "#000000", "stroke_width": 10 })");
    CHECK_FALSE(dark(pixel(s, 17, 50)));
}

// ---- a change at run time asks to redraw the whole widget (stroke past the box included), and the new pixels show

TEST_CASE("shape: a new fill level asks to redraw the box")
{
    Runtime rt;
    Tag* lvl = rt.tag("lvl", TagType::Float, 20, 0, 100);
    lv_obj_t* s = show(R"({ "type": "shape", "x": 20, "y": 20, "w": 60, "h": 80, "fill": "#ff0000", "empty_fill": "#00ff00", "bind": "lvl" })");
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    Asked asked;
    lvl->set(Value::number(80), nullptr);
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(20, 20, 79, 99));
    CHECK(color_near(pixel(s, 50, 50), RED));
}

TEST_CASE("shape: a new fill from the map asks to redraw the box")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    lv_obj_t* s = show(R"({ "type": "shape", "x": 20, "y": 20, "w": 60, "h": 80, "fill": "#ffffff",
        "bind": { "fill": { "tag": "st", "map": { "1": "#00ff00", "2": "#ff0000", "3": "none" } } } })");
    CHECK(color_near(pixel(s, 50, 50), GREEN));
    {
        Asked asked;
        st->set(Value::number(2), nullptr);
        rt.advance(50);
        asked.stop();
        CHECK(asked.covered(20, 20, 79, 99));
        CHECK(color_near(pixel(s, 50, 50), RED));
    }
    Asked asked;
    st->set(Value::number(3), nullptr);            // "none": no fill, the screen shows through
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(20, 20, 79, 99));
    CHECK(color_near(pixel(s, 50, 50), WHITE));
}

TEST_CASE("shape: a new stroke from the map asks to redraw the stroke outside the box too")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    // (a rect / ellipse strokes inside its box; a polygon's stroke is centred on its points) the box is 20 .. 79,
    // 20 .. 99 (w / h from the points), the 10 px stroke on the points at 20 / 80 and 20 / 100 reaches 15 .. 85, 15 .. 105
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "polygon", "x": 20, "y": 20, "points": [[0,0],[60,0],[60,80],[0,80]],
        "fill": "#ffffff", "stroke_width": 10,
        "bind": { "stroke": { "tag": "st", "map": { "1": "#0000ff", "2": "#ff0000", "3": "none" } } } })");
    CHECK(color_near(pixel(s, 16, 50), BLUE));
    {
        Asked asked;
        st->set(Value::number(2), nullptr);
        rt.advance(50);
        asked.stop();
        CHECK(asked.covered(15, 15, 85, 105));
        CHECK(color_near(pixel(s, 16, 50), RED));
        CHECK(color_near(pixel(s, 50, 16), RED));
    }
    {
        Asked asked;
        st->set(Value::number(3), nullptr);        // gone: where it was, outside the box too
        rt.advance(50);
        asked.stop();
        CHECK(asked.covered(15, 15, 85, 105));
        CHECK(color_near(pixel(s, 16, 50), WHITE));
    }
    Asked asked;
    st->set(Value::number(1), nullptr);            // back: where it is now, outside the box too
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(15, 15, 85, 105));
    CHECK(color_near(pixel(s, 16, 50), BLUE));
    CHECK(color_near(pixel(s, 83, 103), BLUE));      // (past the box: right of 79, below 99)
}

TEST_CASE("line: a new stroke colour asks to redraw the stroke outside the box")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 1);
    // no h: the box is 1 px high at y 50, the 20 px stroke reaches 40 .. 60
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 50, "points": [[0,0],[100,0]], "stroke_width": 20,
        "bind": { "stroke": { "tag": "st", "map": { "1": "#00ff00", "2": "#ff0000" } } } })");
    CHECK(color_near(pixel(s, 50, 44), GREEN));
    Asked asked;
    st->set(Value::number(2), nullptr);
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(0, 41, 99, 59));
    CHECK(color_near(pixel(s, 50, 44), RED));
    CHECK(color_near(pixel(s, 50, 56), RED));
}

TEST_CASE("line: a stroke that comes from none asks to redraw where it now reaches, outside the box")
{
    Runtime rt;
    Tag* st = rt.tag("st", TagType::Int, 0);
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 50, "points": [[0,0],[100,0]], "stroke": "none", "stroke_width": 20,
        "bind": { "stroke": { "tag": "st", "map": { "1": "#ff0000" } } } })");
    CHECK(color_near(pixel(s, 50, 44), WHITE));
    Asked asked;
    st->set(Value::number(1), nullptr);
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(0, 41, 99, 59));
    CHECK(color_near(pixel(s, 50, 44), RED));
}

TEST_CASE("line: going stale and back asks to redraw the stroke outside the box")
{
    Runtime rt;
    rt.tag("v", TagType::Int, 100)->set_device_driver("plc");
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 50, "points": [[0,0],[100,0]], "stroke": "#000000", "stroke_width": 20, "bind": "v" })");
    lv_obj_t* o = first(s);
    const lv_color32_t live = pixel(s, 50, 44);
    CHECK(dark(live));
    {
        Asked asked;
        ui_detail::set_stale(o, true);
        rt.advance(50);
        asked.stop();
        CHECK(asked.covered(0, 41, 99, 59));
        CHECK(pixel(s, 50, 44).red > live.red + 40);     // lighter than live
    }
    Asked asked;
    ui_detail::set_stale(o, false);
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(0, 41, 99, 59));
    CHECK(dark(pixel(s, 50, 44)));
}

TEST_CASE("shape: going stale asks to redraw the box and the stroke outside it")
{
    Runtime rt;
    rt.tag("v", TagType::Int, 100)->set_device_driver("plc");
    // (a polygon: its stroke reaches past the box, 15 .. 85, 15 .. 105)
    lv_obj_t* s = show(R"({ "type": "shape", "shape": "polygon", "x": 20, "y": 20, "points": [[0,0],[60,0],[60,80],[0,80]],
        "fill": "#ff0000", "stroke": "#0000ff", "stroke_width": 10, "bind": "v" })");
    lv_obj_t* o = first(s);
    CHECK(color_near(pixel(s, 50, 50), RED));
    CHECK(color_near(pixel(s, 16, 50), BLUE));
    Asked asked;
    ui_detail::set_stale(o, true);
    rt.advance(50);
    asked.stop();
    CHECK(asked.covered(15, 15, 85, 105));
    const lv_color_t want = lv_color_mix(lv_color_hex(0x808080), lv_color_hex(RED), LV_OPA_30);
    CHECK(color_near(pixel(s, 50, 50), lv_color_to_u32(want) & 0xFFFFFF, 6));
    CHECK_FALSE(color_near(pixel(s, 16, 50), BLUE, 6));     // the stroke outside the box is veiled too
}

TEST_CASE("line: disabled and back asks to redraw the stroke outside the box")
{
    Runtime rt;
    lv_obj_t* s = show(R"({ "type": "line", "x": 0, "y": 50, "points": [[0,0],[100,0]], "stroke": "#ff0000", "stroke_width": 20,
                           "style_disabled": { "opa": 80 } })");
    lv_obj_t* o = first(s);
    CHECK(color_near(pixel(s, 50, 44), RED));
    {
        Asked asked;
        lv_obj_add_state(o, LV_STATE_DISABLED);
        rt.advance(400);
        asked.stop();
        CHECK(asked.covered(0, 41, 99, 59));
        const uint8_t g = pixel(s, 50, 44).green;
        CHECK(g > 40);      // 80 % red over white: about 51
        CHECK(g < 65);
    }
    Asked asked;
    lv_obj_remove_state(o, LV_STATE_DISABLED);
    rt.advance(400);
    asked.stop();
    CHECK(asked.covered(0, 41, 99, 59));
    CHECK(color_near(pixel(s, 50, 44), RED));
}

