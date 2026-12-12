// The band of the on-screen keyboard: the name of the field, a box with what is typed (the field's text, its selection
// and cursor), a close button and a line with the range. It goes with the keyboard wherever the keyboard opens, so
// the keyboard may hide the field: the operator still sees which value is typed and what may be typed.
#include <doctest.h>
#include "keypad_helpers.hpp"

#include <string>

using namespace hml;
using hmltest::Runtime;
using namespace kptest;

namespace {

// The close button of the band: the one part of it that takes a press.
lv_obj_t* band_close(lv_obj_t* kb)
{
    lv_obj_t* band = keyboard_band(kb);
    if(!band) return nullptr;
    for(uint32_t i = 0; i < lv_obj_get_child_count(band); i++) {
        lv_obj_t* c = lv_obj_get_child(band, static_cast<int32_t>(i));
        if(lv_obj_is_clickable(c)) return c;
    }
    return nullptr;
}
// The box of the band: the label of the band that shows the text.
lv_obj_t* band_box(lv_obj_t* kb)
{
    lv_obj_t* band = keyboard_band(kb);
    if(!band) return nullptr;
    const std::string text = keyboard_band_text(kb, 1);
    for(uint32_t i = 0; i < lv_obj_get_child_count(band); i++) {
        lv_obj_t* c = lv_obj_get_child(band, static_cast<int32_t>(i));
        if(lv_obj_check_type(c, &lv_label_class) && text == lv_label_get_text(c)) return c;
    }
    return nullptr;
}

lv_obj_t* show(const json& children)
{
    json scr = { { "name", "s" }, { "scrollable", false }, { "children", children } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s);
    REQUIRE(ui().show_screen("s", "none"));
    return s;
}

} // namespace

TEST_SUITE("usability") {

TEST_CASE("band: opens with the field's name, value selected, and range (480x320)")
{
    Display d(480, 320);
    Runtime rt;
    rt.tag("flow", TagType::Int, 80, 20, 120);
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "panel", "x": 0, "y": 154, "w": 480, "h": 48, "scrollable": false, "style": { "pad": 0, "border_width": 0 }, "children": [
            { "type": "label", "text": "Temp", "x": 8, "y": 12 },
            { "type": "numeric_display", "bind": "flow", "input": true, "x": 100, "y": 0, "w": 144, "h": 48 } ] },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* field = lv_obj_get_child(lv_obj_get_child(s, 0), 1);
    finger.tap(field, rt);
    REQUIRE(shown(kb));
    lv_obj_t* band = keyboard_band(kb);
    REQUIRE(shown(band));
    CHECK(keyboard_band_text(kb, 0) == "Temp");
    CHECK(keyboard_band_text(kb, 1) == "80");
    CHECK(keyboard_band_text(kb, 2).find("20 - 120") != std::string::npos);
    // the value selected, as in the field: the first key replaces it
    lv_obj_t* box = band_box(kb);
    REQUIRE(box);
    CHECK(lv_label_get_text_selection_start(box) == 0);
    CHECK(lv_label_get_text_selection_end(box) == 2);
    lv_obj_update_layout(s);
    const lv_area_t b = coords(band), k = coords(kb);
    CHECK_FALSE(overlap(b, k));
    CHECK(b.y2 + 1 == k.y1);                                    // right above the keys
    CHECK(b.y1 >= 0);
    CHECK(b.x1 >= 0);
    CHECK(b.x2 <= 479);
    CHECK(k.y2 == 319);                                         // the keyboard stays at the bottom: the band shows the field
    CHECK(note_obj() == nullptr);                               // no note of the range any more
    lv_obj_send_event(field, LV_EVENT_CANCEL, nullptr);
    CHECK_FALSE(shown(band));
    ui().unload_all();
}

TEST_CASE("band: follows typing and a password field shows stars")
{
    Runtime rt;
    rt.tag("sp", TagType::Float, 42);
    rt.tag("pw", std::string(""));
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "sp", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
        { "type": "password_display", "bind": "pw", "x": 150, "y": 10, "w": 120, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 110 } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* sp = lv_obj_get_child(s, 0);
    lv_obj_t* pw = lv_obj_get_child(s, 1);
    finger.tap(sp, rt);
    REQUIRE(shown(kb));
    CHECK(keyboard_band_text(kb, 1) == "42");
    lv_textarea_add_text(sp, "7");
    CHECK(keyboard_band_text(kb, 1) == "7");
    lv_textarea_add_text(sp, "5");
    CHECK(keyboard_band_text(kb, 1) == "75");
    finger.tap(pw, rt);
    REQUIRE(lv_keyboard_get_textarea(kb) == pw);
    lv_textarea_add_text(pw, "ab");
    CHECK(keyboard_band_text(kb, 1) == "**");
    CHECK(keyboard_band_text(kb, 0).empty());                   // (no row: no name)
    lv_obj_send_event(pw, LV_EVENT_CANCEL, nullptr);
    ui().unload_all();
}

TEST_CASE("band: a press on another field moves the band there")
{
    Runtime rt;
    rt.tag("flow", TagType::Int, 80, 20, 120);
    rt.tag("name", std::string("hello"));
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "panel", "x": 0, "y": 0, "w": 320, "h": 40, "scrollable": false, "style": { "pad": 0, "border_width": 0 }, "children": [
            { "type": "label", "text": "Temp", "x": 8, "y": 10 },
            { "type": "numeric_display", "bind": "flow", "input": true, "x": 100, "y": 0, "w": 120, "h": 36 } ] },
        { "type": "panel", "x": 0, "y": 44, "w": 320, "h": 40, "scrollable": false, "style": { "pad": 0, "border_width": 0 }, "children": [
            { "type": "label", "text": "Name", "x": 8, "y": 10 },
            { "type": "text_display", "bind": "name", "input": true, "x": 100, "y": 0, "w": 120, "h": 36 } ] },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 110 } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* a = lv_obj_get_child(lv_obj_get_child(s, 0), 1);
    lv_obj_t* b = lv_obj_get_child(lv_obj_get_child(s, 1), 1);
    finger.tap(a, rt);
    REQUIRE(shown(kb));
    lv_textarea_add_text(a, "9");
    CHECK(keyboard_band_text(kb, 0) == "Temp");
    CHECK(keyboard_band_text(kb, 1) == "9");
    finger.tap(b, rt);
    REQUIRE(shown(kb));
    REQUIRE(lv_keyboard_get_textarea(kb) == b);
    CHECK(shown(keyboard_band(kb)));
    CHECK(keyboard_band_text(kb, 0) == "Name");
    CHECK(keyboard_band_text(kb, 1) == "hello");
    CHECK(keyboard_band_text(kb, 2).empty());                   // (a text: no range)
    CHECK(ta_text(a) == "80");                                  // (what was typed in the first one went, as before)
    // ... and that is said, next to it - clear of the keys and the band
    lv_obj_t* n = note_obj();
    REQUIRE(n);
    CHECK(std::string(lv_label_get_text(n)).find("Not written") == 0);
    CHECK_FALSE(overlap(n, keyboard_band(kb)));
    CHECK_FALSE(overlap(n, kb));
    lv_obj_send_event(b, LV_EVENT_CANCEL, nullptr);
    ui().unload_all();
}

TEST_CASE("band: a note about a field under the keyboard goes clear of the keys and the band")
{
    Display d(480, 320);
    Runtime rt;
    rt.tag("flow", TagType::Int, 80, 20, 120);
    rt.tag("name", std::string("hello"));
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "flow", "input": true, "x": 8, "y": 250, "w": 144, "h": 48 },
        { "type": "text_display", "bind": "name", "input": true, "x": 8, "y": 8, "w": 144, "h": 40 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* low = lv_obj_get_child(s, 0);
    lv_obj_t* top = lv_obj_get_child(s, 1);
    finger.tap(low, rt);                                        // (under the keys: the band shows it)
    REQUIRE(shown(kb));
    lv_textarea_add_text(low, "9");
    finger.tap(top, rt);
    REQUIRE(lv_keyboard_get_textarea(kb) == top);
    lv_obj_t* n = note_obj();
    REQUIRE(n);                                                 // (the field is under the keys: the note goes above the band)
    CHECK_FALSE(overlap(n, keyboard_band(kb)));
    CHECK_FALSE(overlap(n, kb));
    lv_obj_send_event(top, LV_EVENT_CANCEL, nullptr);
    ui().unload_all();
}

TEST_CASE("band: where keys and band do not fit the screen, the keys give up height - the band never")
{
    Runtime rt;
    rt.tag("sp", TagType::Float, 42);
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "sp", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "100%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    finger.tap(lv_obj_get_child(s, 0), rt);
    REQUIRE(shown(kb));
    lv_obj_t* band = keyboard_band(kb);
    REQUIRE(shown(band));
    lv_obj_update_layout(s);
    const lv_area_t b = coords(band), k = coords(kb), sc = coords(s);
    CHECK(b.y1 >= sc.y1);                                       // the whole band on the screen
    CHECK(b.y2 + 1 == k.y1);
    CHECK(k.y2 <= sc.y2);
    CHECK(lv_area_get_height(&b) >= 36);                        // (at least its close button high)
    lv_obj_send_event(lv_obj_get_child(s, 0), LV_EVENT_CANCEL, nullptr);
    ui().unload_all();
}

TEST_CASE("band: a narrow keyboard on a large display opens next to the field with its band")
{
    Display d(1280, 800);
    Runtime rt;
    rt.tag("sp", TagType::Float, 42);
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "sp", "input": true, "x": 100, "y": 100, "w": 144, "h": 48 },
        { "type": "button", "text": "Run", "x": 400, "y": 100, "w": 100, "h": 40, "on_click": { "action": "set", "tag": "sp", "value": 1 } },
        { "type": "keyboard", "align": "bottom_mid", "w": 480, "h": 300 } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* field = lv_obj_get_child(s, 0);
    lv_obj_t* run = lv_obj_get_child(s, 1);
    finger.tap(field, rt);
    REQUIRE(shown(kb));
    lv_obj_t* band = keyboard_band(kb);
    REQUIRE(shown(band));
    lv_obj_update_layout(s);
    const lv_area_t b = coords(band), k = coords(kb), f = coords(field);
    CHECK(b.y2 + 1 == k.y1);                                    // directly above the keys
    CHECK(b.x1 == k.x1);
    CHECK(b.x2 == k.x2);
    CHECK(k.y2 < 799);                                          // next to the field, not at the bottom edge
    CHECK(b.y1 > f.y2);                                         // (below the field: beside it the keys and band would cover "Run")
    CHECK_FALSE(overlap(b, coords(run)));
    CHECK_FALSE(overlap(k, coords(run)));
    CHECK_FALSE(overlap(b, f));
    lv_obj_send_event(field, LV_EVENT_CANCEL, nullptr);
    ui().unload_all();
}

} // TEST_SUITE("usability")

// A keyboard the screen put inside a panel (review 5, SAF11): the shade lies over the panel; the band is pressable,
// the rest is not.
TEST_CASE("band: a keyboard in a panel - the band is pressable, the rest is not" * doctest::test_suite("safety"))
{
    Display display(480, 320);
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Float, 42);
    Tag* run = rt.tag("run", TagType::Int, 0);
    Tag* stop = rt.tag("stop", TagType::Int, 0);
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "sp", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
        { "type": "button", "text": "Run", "x": 200, "y": 10, "w": 100, "h": 40, "on_click": { "action": "set", "tag": "run", "value": 1 } },
        { "type": "panel", "x": 0, "y": 120, "w": 480, "h": 200, "scrollable": false, "style": { "bg_color": "#808080", "bg_opa": 255, "border_width": 0, "pad": 0, "radius": 0 }, "children": [
            { "type": "button", "text": "Stop", "x": 380, "y": 0, "w": 80, "h": 30, "on_click": { "action": "set", "tag": "stop", "value": 1 } },
            { "type": "keyboard", "x": 0, "y": 40, "w": 360, "h": 130 } ] }
    ])json"));
    rt.advance(50);
    Finger f;
    lv_obj_t* field = lv_obj_get_child(s, 0);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    REQUIRE(lv_obj_get_parent(kb) != s);
    f.tap(field, rt);
    REQUIRE(shown(kb));
    lv_obj_t* band = keyboard_band(kb);
    REQUIRE(shown(band));
    lv_obj_update_layout(s);
    CHECK_FALSE(overlap(band, kb));
    lv_textarea_add_text(field, "7");
    REQUIRE(ta_text(field) == "7");
    // a press on the band (its name / box) is the band's: the keyboard stays open, nothing else is worked
    const lv_area_t b = coords(band);
    f.tap(b.x1 + 4, b.y1 + 4, rt);
    CHECK(shown(kb));
    CHECK(ta_text(field) == "7");
    // its close button: the keyboard closes and what was typed is discarded, as with "Close"
    lv_obj_t* x = band_close(kb);
    REQUIRE(x);
    f.tap(x, rt);
    CHECK_FALSE(shown(kb));
    CHECK_FALSE(shown(band));
    CHECK(ta_text(field) == "42");
    CHECK(note_obj() == nullptr);                               // (pressed on purpose: nothing to say)
    CHECK(sp->get_number() == 42);
    CHECK(stop->get_number() == 0);
    CHECK(run->get_number() == 0);
    // the rest of the panel is not pressable while it is open: a press on "Stop" only closes the keyboard
    f.tap(field, rt);
    REQUIRE(shown(kb));
    f.tap(lv_obj_get_child(lv_obj_get_parent(kb), 0), rt);
    CHECK_FALSE(shown(kb));
    CHECK(stop->get_number() == 0);
    ui().unload_all();
}
