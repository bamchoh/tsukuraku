// The time a screen takes grows with the number of its widgets, not with the square of it (issue 424: a screen of
// 9900 widgets took 4.6 s to open on a PC and 50 - 200 s on a Raspberry Pi 4; with 1000 values changing, every frame
// spent 120 - 150 ms in the layout). Two things in LVGL went through all the widgets for each widget:
//   - every label that waits for the next layout had an event callback of its own on the display, and every event of
//     the display walked them all (cmake/lvgl_label_refr.cmake: one list instead);
//   - a parent that can scroll looked at all its children for every child that got its size or its place
//     (ui.cpp first_layout(): the scrollbars of large parents are off during the first layout);
//   - a layout update walked the whole screen, and a text area asks for one several times whenever its text is set,
//     a meter when it is built (cmake/lvgl_layout_walk.cmake: the walk goes only where something is marked).
// The tests compare the time of 1000 widgets with the time of 8000: eight times as long is what it should be, 30 to 60
// times is what it was. Only the ratio is looked at (a slow machine is slow at both), and the best of several runs.
#include <doctest.h>
#include <algorithm>
#include <chrono>
#include <functional>
#include <string>
#include "lvgl_fixture.hpp"
#include "ui.hpp"

using namespace hml;
using hmltest::Runtime;

namespace {

double best_ms(int runs, const std::function<void()>& before, const std::function<void()>& timed)
{
    double best = 1e30;
    for(int i = 0; i < runs; i++) {
        before();
        const auto t0 = std::chrono::steady_clock::now();
        timed();
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    return best;
}

std::string tag_name(int i) { return "t" + std::to_string(i); }

enum class Kind { Labels, Bars, Mixed, Fields, Meters };

// Labels: n labels, each at its own place on a screen that does not scroll, each showing a tag - their size follows the text.
// Bars:   n bars in a panel that wraps them into rows and scrolls (no label at all).
// Mixed:  labels, bars and LEDs bound to tags in such a panel (what tools/make_stress_project.py makes).
// Fields: n numeric displays (text areas), each at its own place, tall enough for their text.
// Meters: n meters, each at its own place.
json screen_of(Kind kind, int n)
{
    json cells = json::array();
    for(int i = 0; i < n; i++) {
        const std::string t = tag_name(i);
        if(kind == Kind::Fields)
            cells.push_back({ { "type", "numeric_display" }, { "x", (i % 40) * 95 }, { "y", (i / 40) * 52 }, { "w", 90 }, { "h", 48 }, { "bind", t }, { "format", "%.1f" } });
        else if(kind == Kind::Meters)
            cells.push_back({ { "type", "meter" }, { "x", (i % 40) * 64 }, { "y", (i / 40) * 64 }, { "w", 60 }, { "h", 60 }, { "bind", t } });
        else if(kind == Kind::Labels)
            cells.push_back({ { "type", "label" }, { "x", (i % 40) * 30 }, { "y", (i / 40) * 14 }, { "bind", { { "text", { { "tag", t }, { "format", "%.1f" } } } } } });
        else if(kind == Kind::Bars || i % 4 == 2)
            cells.push_back({ { "type", "bar" }, { "w", 40 }, { "h", 12 }, { "min", 0 }, { "max", 100 }, { "bind", t } });
        else if(i % 4 == 3)
            cells.push_back({ { "type", "led" }, { "w", 14 }, { "h", 14 }, { "bind", { { "on", { { "tag", t }, { "gt", 50 } } } } } });
        else
            cells.push_back({ { "type", "label" }, { "w", 40 }, { "h", 16 }, { "bind", { { "text", { { "tag", t }, { "format", "%.1f" } } } } } });
    }
    if(kind == Kind::Labels || kind == Kind::Fields || kind == Kind::Meters) return { { "name", "s" }, { "scrollable", false }, { "children", cells } };
    return { { "name", "s" }, { "scrollable", false },
             { "children", json::array({ { { "type", "panel" }, { "x", 0 }, { "y", 0 }, { "w", 320 }, { "h", 240 }, { "flex", "row_wrap" }, { "children", cells } } }) } };
}

// The screen is built, shown and drawn once: what opening it costs.
double open_ms(Runtime& rt, Kind kind, int n, int runs)
{
    const json def = screen_of(kind, n);
    const double ms = best_ms(runs, [] { ui().unload_all(); }, [&] {
        REQUIRE(ui().build_screen(def, "") != nullptr);
        REQUIRE(ui().show_screen("s", "none"));
        rt.advance(20, 20);
    });
    return ms;
}

// The screen is open; every one of its n tags gets a new value, and the next frame is made.
double frame_ms(Runtime& rt, Kind kind, int n, int runs)
{
    ui().unload_all();
    REQUIRE(ui().build_screen(screen_of(kind, n), "") != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(40, 20);
    double v = 1;
    return best_ms(runs, [&] {
        v += 1.5;
        for(int i = 0; i < n; i++) tags().find(tag_name(i))->set(Value::number(v + i % 7, TagType::Float), nullptr);
    }, [&] { rt.advance(20, 20); });
}

constexpr int kSmall = 1000, kLarge = 8000;        // eight times as many widgets ...
constexpr double kBound = 16.0;                    // ... may take up to sixteen times as long (it was 30 to 60 times)

void make_tags(Runtime& rt) { for(int i = 0; i < kLarge; i++) rt.tag(tag_name(i), TagType::Float, 0); }

} // namespace

TEST_SUITE("performance efficiency") {

TEST_CASE("a screen of 8000 labels opens in about eight times the time of 1000 (issue 424)")
{
    Runtime rt;
    make_tags(rt);
    const double a = open_ms(rt, Kind::Labels, kSmall, 5), b = open_ms(rt, Kind::Labels, kLarge, 3);
    MESSAGE("labels: " << kSmall << " open in " << a << " ms, " << kLarge << " in " << b << " ms (x " << b / a << ")");
    CHECK(b / a < kBound);
}

TEST_CASE("a scrolling panel of 8000 bars opens in about eight times the time of 1000 (issue 424)")
{
    Runtime rt;
    make_tags(rt);
    const double a = open_ms(rt, Kind::Bars, kSmall, 5), b = open_ms(rt, Kind::Bars, kLarge, 3);
    MESSAGE("bars in a panel that scrolls: " << kSmall << " open in " << a << " ms, " << kLarge << " in " << b << " ms (x " << b / a << ")");
    CHECK(b / a < kBound);
}

TEST_CASE("a scrolling panel of 8000 labels, bars and LEDs opens in about eight times the time of 1000 (issue 424)")
{
    Runtime rt;
    make_tags(rt);
    const double a = open_ms(rt, Kind::Mixed, kSmall, 5), b = open_ms(rt, Kind::Mixed, kLarge, 3);
    MESSAGE("mixed: " << kSmall << " open in " << a << " ms, " << kLarge << " in " << b << " ms (x " << b / a << ")");
    CHECK(b / a < kBound);
}

TEST_CASE("a frame in which 8000 labels show a new value takes about eight times the time of 1000 (issue 424)")
{
    Runtime rt;
    make_tags(rt);
    const double a = frame_ms(rt, Kind::Labels, kSmall, 5), b = frame_ms(rt, Kind::Labels, kLarge, 5);
    MESSAGE("labels, every value changed: a frame of " << kSmall << " takes " << a << " ms, of " << kLarge << " " << b << " ms (x " << b / a << ")");
    CHECK(b / a < kBound);
}

TEST_CASE("a screen of 4000 numeric displays opens in about eight times the time of 500 (issue 424)")
{
    Runtime rt;
    make_tags(rt);
    const double a = open_ms(rt, Kind::Fields, 500, 5), b = open_ms(rt, Kind::Fields, 4000, 3);
    MESSAGE("numeric displays: 500 open in " << a << " ms, 4000 in " << b << " ms (x " << b / a << ")");
    CHECK(b / a < kBound);
    // (not held to the bound: every new value starts short animations in the text area, and LVGL goes through the
    // list of all animations for each)
    const double fa = frame_ms(rt, Kind::Fields, 500, 3), fb = frame_ms(rt, Kind::Fields, 4000, 3);
    MESSAGE("numeric displays, every value changed: a frame of 500 takes " << fa << " ms, of 4000 " << fb << " ms (x " << fb / fa << ")");
}

TEST_CASE("a screen of 2000 meters opens in about eight times the time of 250 (issue 424)")
{
    Runtime rt;
    make_tags(rt);
    const double a = open_ms(rt, Kind::Meters, 250, 5), b = open_ms(rt, Kind::Meters, 2000, 3);
    MESSAGE("meters: 250 open in " << a << " ms, 2000 in " << b << " ms (x " << b / a << ")");
    CHECK(b / a < kBound);
}

// What the first layout must not change: the scrollbars are back, and the widgets are where they belong.
TEST_CASE("the first layout of a screen: the scrollbar of a large panel is as the screen says, and its children have their places")
{
    Runtime rt;
    make_tags(rt);
    for(const char* mode : { "", "on", "off", "active" }) {
        ui().unload_all();
        json def = screen_of(Kind::Bars, 200);
        if(*mode) def["children"][0]["scrollbar"] = mode;
        lv_obj_t* scr = ui().build_screen(def, "");
        REQUIRE(scr != nullptr);
        lv_obj_t* panel = lv_obj_get_child(scr, 0);
        REQUIRE(lv_obj_get_child_count(panel) == 200);
        const lv_scrollbar_mode_t want = std::string(mode) == "on" ? LV_SCROLLBAR_MODE_ON : std::string(mode) == "off" ? LV_SCROLLBAR_MODE_OFF
                                       : std::string(mode) == "active" ? LV_SCROLLBAR_MODE_ACTIVE : LV_SCROLLBAR_MODE_AUTO;
        CHECK(lv_obj_get_scrollbar_mode(panel) == want);
        // laid out already, before the screen is shown: the last bar is far below the first, and the panel scrolls
        lv_obj_t* first = lv_obj_get_child(panel, 0);
        lv_obj_t* last = lv_obj_get_child(panel, 199);
        CHECK(lv_obj_get_width(first) == 40);
        CHECK(lv_obj_get_y(last) > lv_obj_get_y(first) + 240);
        CHECK(lv_obj_get_scroll_bottom(panel) > 0);
        const int32_t y_built = lv_obj_get_y(last);
        REQUIRE(ui().show_screen("s", "none"));
        rt.advance(40, 20);
        CHECK(lv_obj_get_y(last) == y_built);                 // (the frame moved nothing)
        CHECK(lv_obj_get_scrollbar_mode(panel) == want);
    }
}

}
