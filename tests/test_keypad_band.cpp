// The band of the on-screen keyboard: the name of the field, a box with what is typed (the field's text, its selection
// and cursor), a close button and a line with the range. It goes with the keyboard wherever the keyboard opens, so
// the keyboard may hide the field: the operator still sees which value is typed and what may be typed.
#include <doctest.h>
#include <cctype>
#include "system_i18n.hpp"
#include "keypad_helpers.hpp"
#include "src/widgets/buttonmatrix/lv_buttonmatrix_private.h"   // the areas of the two "OK" cells

#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
using namespace kptest;
using hmltest::color_near;
using hmltest::pixel;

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

TEST_CASE("band: a keyboard a few px from the bottom of a low popup makes room for its band above")
{
    Display d(1024, 600);
    Runtime rt;
    rt.tag("sp", TagType::Float, 42, 0, 120);
    Finger finger;
    REQUIRE(ui().add_screen(J(R"json({ "name": "main", "children": [] })json"), ""));
    REQUIRE(ui().add_screen(J(R"json({ "name": "pop", "popup": true, "x": 16, "y": 184, "w": 992, "h": 400, "align": "top_left",
        "scrollable": false, "style": { "pad": 0, "border_width": 2 }, "children": [
        { "type": "numeric_display", "bind": "sp", "input": true, "x": 208, "y": 64, "w": 208, "h": 56 },
        { "type": "keyboard", "align": "bottom_right", "x": -16, "y": -16, "w": 480, "h": 320 } ] })json"), ""));
    REQUIRE(ui().show_screen("main", "none"));
    REQUIRE(ui().open_popup("pop"));
    rt.advance(50);
    lv_obj_t* box = lv_obj_get_child(lv_obj_get_child(lv_layer_top(), -1), 0);
    lv_obj_t* kb = find_class(box, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* field = lv_obj_get_child(box, 0);
    finger.tap(field, rt);
    REQUIRE(shown(kb));
    lv_obj_update_layout(box);
    const lv_area_t b = coords(keyboard_band(kb)), k = coords(kb), p = coords(box);
    CHECK(b.y1 >= p.y1);                                        // the whole band in the popup (it was below the keys, cut)
    CHECK(b.y2 <= p.y2);
    CHECK(k.y2 <= p.y2);
    CHECK_FALSE(overlap(b, k));
    lv_obj_send_event(field, LV_EVENT_CANCEL, nullptr);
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

namespace {
void send(lv_obj_t* o, lv_event_code_t c) { lv_obj_send_event(o, c, nullptr); }
// The indexes of the buttons of the keyboard whose text is the given one (line breaks are not buttons).
std::vector<uint32_t> keys_with(lv_obj_t* kb, const std::string& text)
{
    std::vector<uint32_t> out;
    const char* const* map = lv_buttonmatrix_get_map(kb);
    uint32_t idx = 0;
    for(const char* const* k = map; **k != '\0'; k++) {
        if(std::string(*k) == "\n") continue;
        if(text == *k) out.push_back(idx);
        idx++;
    }
    return out;
}
} // namespace

TEST_SUITE("usability") {

TEST_CASE("keys: no Close key on any layout")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 7);
    lv_obj_t* s = show(J(R"json([ { "type": "numeric_display", "bind": "n", "input": true }, { "type": "keyboard" } ])json"));
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    for(lv_keyboard_mode_t mode : { LV_KEYBOARD_MODE_TEXT_LOWER, LV_KEYBOARD_MODE_TEXT_UPPER, LV_KEYBOARD_MODE_SPECIAL,
                                     LV_KEYBOARD_MODE_NUMBER, LV_KEYBOARD_MODE_USER_1, LV_KEYBOARD_MODE_USER_2 }) {
        CAPTURE(static_cast<int>(mode));
        lv_keyboard_set_mode(kb, mode);
        CHECK(keys_with(kb, "Close").empty());
        if(mode != LV_KEYBOARD_MODE_USER_1 && mode != LV_KEYBOARD_MODE_USER_2) CHECK_FALSE(keys_with(kb, "OK").empty());    // (the accents layouts need a font with them)
    }
    ui().unload_all();
}

TEST_CASE("keys: the letters in the order of the system screens' language - QWERTZ for German, else QWERTY (#191)")
{
    struct Want { const char* lang; uint32_t a, q, w, y, z; };
    // (the button indexes: row 1 is "1#" q w e r t y u i o p, row 2 shift a s d ..., row 3 "_" "-" z x c ...)
    // (French: AZERTY is in ui_input.cpp for when the system screens have French - not yet: it falls back to English)
    for(const Want& w : { Want{ "en", 13, 1, 2, 6, 25 }, Want{ "de", 13, 1, 2, 25, 6 }, Want{ "fr", 13, 1, 2, 6, 25 } }) {
        INFO(w.lang);
        Runtime rt;
        set_system_language(w.lang);
        rt.tag("t", TagType::String, 0);
        lv_obj_t* s = show(J(R"json([ { "type": "text_display", "bind": "t", "input": true }, { "type": "keyboard" } ])json"));
        lv_obj_t* kb = find_class(s, &lv_keyboard_class);
        REQUIRE(kb);
        for(lv_keyboard_mode_t mode : { LV_KEYBOARD_MODE_TEXT_LOWER, LV_KEYBOARD_MODE_TEXT_UPPER }) {
            lv_keyboard_set_mode(kb, mode);
            const bool up = mode == LV_KEYBOARD_MODE_TEXT_UPPER;
            auto key = [&](char c) { const char t[2] = { up ? static_cast<char>(std::toupper(c)) : c, 0 }; const auto k = keys_with(kb, t); return k.empty() ? 999u : k[0]; };
            CHECK(key('a') == w.a);
            CHECK(key('q') == w.q);
            CHECK(key('w') == w.w);
            CHECK(key('y') == w.y);
            CHECK(key('z') == w.z);
        }
        ui().unload_all();
        set_system_language("en");
    }
}

TEST_CASE("keys: both OK cells confirm")
{
    Runtime rt;
    Tag* n = rt.tag("n", TagType::Float, 7);
    lv_obj_t* s = show(J(R"json([ { "type": "numeric_display", "bind": "n", "input": true }, { "type": "keyboard" } ])json"));
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    lv_obj_t* field = lv_obj_get_child(s, 0);
    REQUIRE(kb);
    for(int which = 0; which < 2; which++) {
        CAPTURE(which);
        send(field, LV_EVENT_FOCUSED);
        send(field, LV_EVENT_CLICKED);
        REQUIRE(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER);
        const std::vector<uint32_t> ok = keys_with(kb, "OK");
        REQUIRE(ok.size() == 2);                                // number pad: OK in rows 3 and 4
        CHECK(ok[0] == 11);
        CHECK(ok[1] == 15);
        lv_textarea_set_text(field, which ? "33" : "22");
        lv_buttonmatrix_set_selected_button(kb, ok[static_cast<size_t>(which)]);
        send(kb, LV_EVENT_VALUE_CHANGED);
        CHECK_FALSE(shown(kb));
        CHECK(n->get_number() == doctest::Approx(which ? 33 : 22));
    }
    ui().unload_all();
}

TEST_CASE("keys: OK is drawn as one key")
{
    Display d(480, 320);
    Runtime rt;
    rt.tag("n", TagType::Float, 7);
    Finger finger;
    lv_obj_t* s = show(J(R"json([ { "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 10, "w": 100, "h": 40 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    finger.tap(lv_obj_get_child(s, 0), rt);
    REQUIRE(shown(kb));
    REQUIRE(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER);
    rt.advance(400);
    lv_obj_update_layout(s);
    lv_area_t a;
    lv_obj_get_coords(kb, &a);
    const int32_t gap = lv_obj_get_style_pad_row(kb, LV_PART_MAIN);
    const int32_t content_h = lv_obj_get_content_height(kb);
    const int32_t row_h = (content_h - 3 * gap) / 4;
    const int32_t top = a.y1 + lv_obj_get_style_pad_top(kb, LV_PART_MAIN);
    const int32_t x = a.x2 - lv_obj_get_style_pad_right(kb, LV_PART_MAIN) - 8;          // inside the OK column
    const int32_t gap_y = top + 2 * (row_h + gap) + row_h + gap / 2;                          // between rows 3 and 4
    CHECK(gap >= 2);
    const lv_color_t primary = lv_theme_get_color_primary(kb);
    const uint32_t rgb = (static_cast<uint32_t>(primary.red) << 16) | (static_cast<uint32_t>(primary.green) << 8) | primary.blue;
    CHECK(color_near(pixel(s, x, top + 2 * (row_h + gap) + row_h / 2 - 8), rgb, 4));      // row 3 (beside the label)
    CHECK(color_near(pixel(s, x, gap_y), rgb, 4));                                       // the gap: still the key
    CHECK(color_near(pixel(s, x, top + 3 * (row_h + gap) + row_h / 2), rgb, 4));       // row 4: one colour with it
    // the column left of it (backspace/clear, 7 8 9) has the gap as a gap
    const int32_t xl = a.x2 - lv_obj_get_style_pad_right(kb, LV_PART_MAIN) - 8 - lv_obj_get_width(kb) / 2;       // (the column of 7 8 9: OK is two fifths wide)
    CHECK_FALSE(color_near(pixel(s, xl, gap_y), rgb, 4));
    ui().unload_all();
}

namespace {
std::vector<uint32_t> s_frame;      // the display as flushed (XRGB8888), for frame_cb
int32_t s_frame_w = 0;

void frame_cb(lv_display_t* disp, const lv_area_t* a, uint8_t* px)
{
    const int32_t w = lv_area_get_width(a);
    const bool rgb565 = lv_display_get_color_format(disp) == LV_COLOR_FORMAT_RGB565;
    for(int32_t y = a->y1; y <= a->y2; y++)
        for(int32_t x = a->x1; x <= a->x2; x++) {
            const size_t i = static_cast<size_t>((y - a->y1) * w + (x - a->x1));
            uint32_t c;
            if(rgb565) {
                const uint16_t v = reinterpret_cast<const uint16_t*>(px)[i];
                c = (((v >> 11) & 0x1fu) << 19) | (((v >> 5) & 0x3fu) << 10) | ((v & 0x1fu) << 3);
            }
            else c = reinterpret_cast<const uint32_t*>(px)[i];
            s_frame[static_cast<size_t>(y) * s_frame_w + x] = c;
        }
    hmltest::Lvgl::get().flushes++;
    lv_display_flush_ready(disp);
}
} // namespace

// The display draws in bands of a few lines (partial rendering, as on the Pi): a band that holds
// only the lower "OK" cell must still draw the key there (the lower half of OK was cut off).
TEST_CASE("keys: OK is whole when the display draws in bands")
{
    Display d(480, 320);
    Runtime rt;
    rt.tag("n", TagType::Float, 7);
    Finger finger;
    lv_display_t* disp = hmltest::Lvgl::get().disp;
    for(int pct = 40; pct <= 60; pct += 1) {
        CAPTURE(pct);
        const std::string screen = R"json([ { "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 10, "w": 100, "h": 40 },
            { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": ")json" + std::to_string(pct) + R"json(%" } ])json";
        lv_obj_t* s = show(J(screen.c_str()));
        rt.advance(50);
        lv_obj_t* kb = find_class(s, &lv_keyboard_class);
        REQUIRE(kb);
        finger.tap(lv_obj_get_child(s, 0), rt);
        REQUIRE(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER);
        rt.advance(400);
        lv_obj_update_layout(s);
        const std::vector<uint32_t> ok = keys_with(kb, "OK");
        REQUIRE(ok.size() == 2);
        lv_area_t k, top = reinterpret_cast<lv_buttonmatrix_t*>(kb)->button_areas[ok[0]],
                     bottom = reinterpret_cast<lv_buttonmatrix_t*>(kb)->button_areas[ok[1]];
        lv_obj_get_coords(kb, &k);
        s_frame_w = lv_display_get_horizontal_resolution(disp);
        s_frame.assign(static_cast<size_t>(s_frame_w) * lv_display_get_vertical_resolution(disp), 0);
        lv_display_set_flush_cb(disp, frame_cb);
        lv_obj_invalidate(s);
        lv_refr_now(disp);
        lv_display_set_flush_cb(disp, [](lv_display_t* dd, const lv_area_t*, uint8_t*) {        // (the fixture's: it counts)
            hmltest::Lvgl::get().flushes++;
            lv_display_flush_ready(dd);
        });
        const lv_color_t primary = lv_theme_get_color_primary(kb);
        const uint32_t rgb = (static_cast<uint32_t>(primary.red) << 16) | (static_cast<uint32_t>(primary.green) << 8) | primary.blue;
        const int32_t x = k.x1 + top.x2 - 8;          // inside the OK column, clear of the label
        int bad = 0;
        for(int32_t y = k.y1 + top.y1 + 6; y <= k.y1 + bottom.y2 - 6; y++) {
            const uint32_t c = s_frame[static_cast<size_t>(y) * s_frame_w + x];
            lv_color32_t px{};
            px.blue = c & 0xff; px.green = (c >> 8) & 0xff; px.red = (c >> 16) & 0xff;
            if(!color_near(px, rgb, 8)) bad++;          // (8: an RGB565 display)
        }
        CHECK(bad == 0);
        ui().unload_all();
    }
}

} // TEST_SUITE

// ---- a value refused at OK: the keyboard stays open, the band says why ----
namespace {
// A key of the keyboard pressed as the button matrix does: selected, then "value changed".
void key(lv_obj_t* kb, const std::string& text)
{
    const std::vector<uint32_t> at = keys_with(kb, text);
    REQUIRE_FALSE(at.empty());
    lv_buttonmatrix_set_selected_button(kb, at[0]);
    send(kb, LV_EVENT_VALUE_CHANGED);
}
void ok(lv_obj_t* kb) { key(kb, keyboard_done_text()); }
void type(lv_obj_t* kb, const std::string& digits)
{
    for(char c : digits) key(kb, std::string(1, c));
}

// flow 20..120 in a field, a "Run" button beside it, the keyboard at the bottom.
struct Flow {
    Runtime rt;
    Tag* flow = nullptr;
    Tag* run = nullptr;
    lv_obj_t *s = nullptr, *field = nullptr, *b_run = nullptr, *kb = nullptr;
    Finger finger;
    Flow()
    {
        flow = rt.tag("flow", TagType::Int, 80, 20, 120);
        run = rt.tag("run", TagType::Int, 0);
        s = show(J(R"json([
            { "type": "numeric_display", "bind": "flow", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
            { "type": "button", "text": "Run", "x": 200, "y": 10, "w": 100, "h": 40, "on_click": { "action": "set", "tag": "run", "value": 1 } },
            { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
        rt.advance(50);
        field = lv_obj_get_child(s, 0);
        b_run = lv_obj_get_child(s, 1);
        kb = find_class(s, &lv_keyboard_class);
        REQUIRE(kb);
        finger.tap(field, rt);
        REQUIRE(shown(kb));
        REQUIRE(lv_keyboard_get_textarea(kb) == field);
    }
    ~Flow() { ui().unload_all(); }
    void refuse_130()
    {
        type(kb, "130");
        REQUIRE(ta_text(field) == "130");
        ok(kb);
    }
};
} // namespace

TEST_SUITE("usability") {

TEST_CASE("OK refused: out of range keeps the keyboard open with the typed value and a red line")
{
    Flow f;
    f.refuse_130();
    CHECK(shown(f.kb));
    CHECK(shown(keyboard_band(f.kb)));
    CHECK(lv_keyboard_get_textarea(f.kb) == f.field);
    CHECK(keyboard_band_text(f.kb, 1) == "130");
    CHECK(ta_text(f.field) == "130");
    const std::string line = keyboard_band_text(f.kb, 2);
    CHECK(line.find("Not written: out of range") != std::string::npos);
    CHECK(line.find("20 - 120") != std::string::npos);
    CHECK(f.flow->get_number() == 80);
    CHECK(note_obj() == nullptr);                               // (said in the band, not beside the field)
}

TEST_CASE("OK refused: the field's on_ready action does not run; an accepted OK runs it")
{
    Runtime rt;
    Tag* flow = rt.tag("flow", TagType::Int, 80, 20, 120);
    Tag* other = rt.tag("other", TagType::Int, 0);
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "flow", "input": true, "x": 10, "y": 10, "w": 120, "h": 36,
          "on_ready": { "action": "set", "tag": "other", "value": 7 } },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* field = lv_obj_get_child(s, 0);
    finger.tap(field, rt);
    REQUIRE(shown(kb));
    type(kb, "130");
    ok(kb);
    CHECK(shown(kb));
    CHECK(other->get_number() == 0);
    CHECK(flow->get_number() == 80);
    type(kb, "90");                                            // (replaces the refused text)
    ok(kb);
    CHECK_FALSE(shown(kb));
    CHECK(flow->get_number() == 90);
    CHECK(other->get_number() == 7);
    ui().unload_all();
}

TEST_CASE("OK refused: the field's on_ready goto does not change the screen")
{
    Runtime rt;
    rt.tag("flow", TagType::Int, 80, 20, 120);
    Finger finger;
    ui().build_screen(J(R"json({ "name": "other", "children": [] })json"), "");
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "flow", "input": true, "x": 10, "y": 10, "w": 120, "h": 36,
          "on_ready": { "action": "goto", "screen": "other" } },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    finger.tap(lv_obj_get_child(s, 0), rt);
    REQUIRE(shown(kb));
    type(kb, "130");
    ok(kb);
    CHECK(shown(kb));
    REQUIRE(ui().current_screen());
    CHECK(*ui().current_screen() == "s");
    type(kb, "90");
    ok(kb);
    CHECK(*ui().current_screen() == "other");
    ui().unload_all();
}

TEST_CASE("OK refused: the typed text is selected - a digit replaces it, backspace edits it")
{
    Flow f;
    f.refuse_130();
    lv_obj_t* box = band_box(f.kb);
    REQUIRE(box);
    CHECK(lv_label_get_text_selection_start(box) == 0);
    CHECK(lv_label_get_text_selection_end(box) == 3);
    type(f.kb, "90");
    CHECK(ta_text(f.field) == "90");
    ok(f.kb);
    CHECK(f.flow->get_number() == 90);
    CHECK_FALSE(shown(f.kb));
}

TEST_CASE("OK refused: backspace after the refusal removes one character")
{
    Flow f;
    f.refuse_130();
    key(f.kb, LV_SYMBOL_BACKSPACE);
    CHECK(ta_text(f.field) == "13");
}

TEST_CASE("OK refused: a hardware key goes to the field and the red goes")
{
    Flow f;
    f.refuse_130();
    REQUIRE(keyboard_band_text(f.kb, 2).find("Not written") != std::string::npos);
    lv_textarea_add_text(f.field, "5");                        // (as a USB keyboard types: straight into the field)
    CHECK(keyboard_band_text(f.kb, 2).find("Not written") == std::string::npos);
    CHECK(keyboard_band_text(f.kb, 2).find("20 - 120") != std::string::npos);
    CHECK(keyboard_band_text(f.kb, 1) == "5");                 // (the refused text was selected: a key replaces it)
    CHECK(shown(f.kb));
}

TEST_CASE("band: a plain textarea refused at a key puts its note clear of the keys and the band")
{
    for(const bool wide : { false, true }) {
        Display d(wide ? 480 : 320, wide ? 320 : 240);
        Runtime rt;
        rt.tag("flow", TagType::Int, 80, 20, 120);
        Finger finger;
        lv_obj_t* s = show(J(R"json([
            { "type": "textarea", "bind": "flow", "x": 8, "y": 190, "w": 144, "h": 40 },
            { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
        rt.advance(50);
        lv_obj_t* kb = find_class(s, &lv_keyboard_class);
        REQUIRE(kb);
        lv_obj_t* field = lv_obj_get_child(s, 0);
        finger.tap(field, rt);
        REQUIRE(shown(kb));
        REQUIRE(lv_keyboard_get_textarea(kb) == field);
        lv_textarea_set_text(field, "");
        lv_textarea_add_text(field, "130");
        lv_obj_t* n = note_obj();
        REQUIRE(n);
        CHECK(std::string(lv_label_get_text(n)).find("Not written: out of range") == 0);
        CHECK_FALSE(overlap(n, keyboard_band(kb)));
        CHECK_FALSE(overlap(n, kb));
        lv_obj_send_event(field, LV_EVENT_CANCEL, nullptr);
        ui().unload_all();
    }
}

TEST_CASE("OK refused: the next key clears the red; a value in range then writes and closes")
{
    Flow f;
    f.refuse_130();
    REQUIRE(keyboard_band_text(f.kb, 2).find("Not written") != std::string::npos);
    key(f.kb, LV_SYMBOL_BACKSPACE);
    CHECK(keyboard_band_text(f.kb, 2).find("Not written") == std::string::npos);
    CHECK(keyboard_band_text(f.kb, 2).find("20 - 120") != std::string::npos);     // (the range again)
    CHECK(ta_text(f.field) == "13");
    key(f.kb, LV_SYMBOL_BACKSPACE);
    key(f.kb, LV_SYMBOL_BACKSPACE);
    type(f.kb, "90");
    REQUIRE(ta_text(f.field) == "90");
    ok(f.kb);
    CHECK(f.flow->get_number() == 90);
    CHECK_FALSE(shown(f.kb));
    CHECK_FALSE(shown(keyboard_band(f.kb)));
    CHECK(ta_text(f.field) == "90");
}

TEST_CASE("OK refused: OK again without a key is refused again - the keyboard stays")
{
    Flow f;
    f.refuse_130();
    ok(f.kb);
    CHECK(shown(f.kb));
    CHECK(ta_text(f.field) == "130");
    CHECK(keyboard_band_text(f.kb, 2).find("Not written: out of range") != std::string::npos);
    CHECK(f.flow->get_number() == 80);
}

// A field with a unit: the box has the number alone - what is typed - and the unit stands beside the box (#650).
TEST_CASE("band: a field's unit stands beside the box, not in it")
{
    Display d(480, 320);
    Runtime rt;
    Tag* flow = rt.tag("flow", TagType::Int, 80, 20, 120);
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "flow", "unit": " L/min", "input": true, "x": 10, "y": 10, "w": 160, "h": 40 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* field = lv_obj_get_child(s, 0);
    CHECK(ta_text(field) == "80 L/min");                        // (the field itself keeps its unit)
    finger.tap(field, rt);
    REQUIRE(shown(kb));
    CHECK(keyboard_band_text(kb, 1) == "80");
    CHECK(keyboard_band_text(kb, 3) == "L/min");
    lv_obj_t* box = band_box(kb);
    REQUIRE(box);
    CHECK(lv_label_get_text_selection_start(box) == 0);         // (all of the number selected: the first key replaces it)
    CHECK(lv_label_get_text_selection_end(box) == 2);
    // the unit right of the box, on its row, clear of the close button
    lv_obj_t* band = keyboard_band(kb);
    lv_obj_t* unit = nullptr;
    for(uint32_t i = 0; i < lv_obj_get_child_count(band); i++) {
        lv_obj_t* c = lv_obj_get_child(band, static_cast<int32_t>(i));
        if(lv_obj_check_type(c, &lv_label_class) && std::string(lv_label_get_text(c)) == "L/min") unit = c;
    }
    REQUIRE(unit);
    lv_obj_update_layout(s);
    const lv_area_t bx = coords(box), u = coords(unit), x = coords(band_close(kb));
    CHECK(u.x1 > bx.x2);
    CHECK(u.x2 < x.x1);
    CHECK(u.y1 >= bx.y1);
    CHECK(u.y2 <= bx.y2);
    // typing: the box has the digits, the unit stays
    type(kb, "95");
    CHECK(keyboard_band_text(kb, 1) == "95");
    CHECK(keyboard_band_text(kb, 3) == "L/min");
    ok(kb);
    CHECK(flow->get_number() == 95);
    CHECK(ta_text(field) == "95 L/min");
    ui().unload_all();
}

TEST_CASE("band: a field without a unit has none beside the box")
{
    Flow f;
    CHECK(keyboard_band_text(f.kb, 1) == "80");
    CHECK(keyboard_band_text(f.kb, 3) == "");
}

// The caret of a field is drawn only while the field is focused (the theme's cursor style): a field the keyboard has
// left must not look as if it were still typed into (#652).
TEST_CASE("caret: gone from the field when the keyboard closes - by OK, by the band's close, by a press beside it")
{
    SUBCASE("OK")
    {
        Flow f;
        CHECK(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
        type(f.kb, "100");
        ok(f.kb);
        REQUIRE_FALSE(shown(f.kb));
        CHECK(f.flow->get_number() == 100);
        CHECK_FALSE(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
        // opened again: the caret is back
        f.finger.tap(f.field, f.rt);
        REQUIRE(shown(f.kb));
        CHECK(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
    }
    SUBCASE("the band's close")
    {
        Flow f;
        lv_obj_t* x = band_close(f.kb);
        REQUIRE(x);
        f.finger.tap(x, f.rt);
        REQUIRE_FALSE(shown(f.kb));
        CHECK_FALSE(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
        f.finger.tap(f.field, f.rt);
        REQUIRE(shown(f.kb));
        CHECK(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
    }
    SUBCASE("a press beside it")
    {
        Flow f;
        f.finger.tap(f.b_run, f.rt);
        REQUIRE_FALSE(shown(f.kb));
        CHECK_FALSE(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
        f.finger.tap(f.field, f.rt);
        REQUIRE(shown(f.kb));
        CHECK(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
    }
    SUBCASE("a refused OK keeps it")
    {
        Flow f;
        f.refuse_130();
        REQUIRE(shown(f.kb));
        CHECK(lv_obj_has_state(f.field, LV_STATE_FOCUSED));
    }
}

// Issue #651: Clear, then OK on the empty field did nothing that could be seen (the keyboard stayed, no word).
TEST_CASE("OK refused: an empty number field keeps the keyboard open and says to type a value")
{
    Flow f;
    key(f.kb, "Clear");
    REQUIRE(ta_text(f.field) == "");
    ok(f.kb);
    CHECK(shown(f.kb));
    CHECK(lv_keyboard_get_textarea(f.kb) == f.field);
    CHECK(keyboard_band_text(f.kb, 2).find("Not written: no value") != std::string::npos);
    CHECK(f.flow->get_number() == 80);
    type(f.kb, "90");                                          // a key clears the red; a value then writes and closes
    CHECK(keyboard_band_text(f.kb, 2).find("Not written") == std::string::npos);
    ok(f.kb);
    CHECK_FALSE(shown(f.kb));
    CHECK(f.flow->get_number() == 90);
}

TEST_CASE("OK refused, then the band's close: nothing written, field shows the tag, no note")
{
    Flow f;
    f.refuse_130();
    REQUIRE(shown(f.kb));
    lv_obj_t* x = band_close(f.kb);
    REQUIRE(x);
    f.finger.tap(x, f.rt);
    CHECK_FALSE(shown(f.kb));
    CHECK_FALSE(shown(keyboard_band(f.kb)));
    CHECK(ta_text(f.field) == "80");
    CHECK(f.flow->get_number() == 80);
    CHECK(note_obj() == nullptr);
    // opened again: the band has the range, not the old refusal
    f.finger.tap(f.field, f.rt);
    REQUIRE(shown(f.kb));
    CHECK(keyboard_band_text(f.kb, 2).find("Not written") == std::string::npos);
    CHECK(keyboard_band_text(f.kb, 1) == "80");
}

TEST_CASE("OK refused, then a press beside the keyboard: discarded, the press reaches nothing")
{
    Flow f;
    f.refuse_130();
    REQUIRE(shown(f.kb));
    f.finger.tap(f.b_run, f.rt);
    CHECK_FALSE(shown(f.kb));
    CHECK_FALSE(shown(keyboard_band(f.kb)));
    CHECK(f.run->get_number() == 0);                            // (#385: the press that closes works nothing)
    CHECK(ta_text(f.field) == "80");
    CHECK(f.flow->get_number() == 80);
}

TEST_CASE("OK refused: not a number / whole numbers only go to the band; a password field's error has no typed text")
{
    Runtime rt;
    Tag* n = rt.tag("n", TagType::Int, 5);
    Tag* pin = rt.tag("pin", TagType::Int, 1234);
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
        { "type": "numeric_display", "bind": "pin", "input": true, "password": true, "x": 150, "y": 10, "w": 120, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* fn = lv_obj_get_child(s, 0);
    lv_obj_t* fp = lv_obj_get_child(s, 1);

    finger.tap(fn, rt);
    REQUIRE(lv_keyboard_get_textarea(kb) == fn);
    lv_textarea_set_text(fn, "1-2");
    ok(kb);
    CHECK(shown(kb));
    CHECK(ta_text(fn) == "1-2");
    CHECK(keyboard_band_text(kb, 2).find("Not written: not a number") != std::string::npos);
    CHECK(keyboard_band_text(kb, 2).find("1-2") != std::string::npos);    // (what was typed, said)
    lv_textarea_set_text(fn, "1.5");
    ok(kb);
    CHECK(shown(kb));
    CHECK(keyboard_band_text(kb, 2).find("Not written: whole numbers only") != std::string::npos);
    CHECK(n->get_number() == 5);
    CHECK(note_obj() == nullptr);

    finger.tap(fp, rt);
    REQUIRE(lv_keyboard_get_textarea(kb) == fp);
    lv_textarea_set_text(fp, "1-2");
    ok(kb);
    CHECK(shown(kb));
    CHECK(keyboard_band_text(kb, 1) == "***");
    const std::string line = keyboard_band_text(kb, 2);
    CHECK(line.find("Not written: not a number") != std::string::npos);
    CHECK(line.find("1-2") == std::string::npos);               // never what was typed into a password field
    CHECK(line.find("1") == std::string::npos);
    lv_textarea_set_text(fp, "1.5");
    ok(kb);
    CHECK(shown(kb));
    CHECK(keyboard_band_text(kb, 2).find("Not written: whole numbers only") != std::string::npos);
    CHECK(keyboard_band_text(kb, 2).find("1.5") == std::string::npos);
    CHECK(pin->get_number() == 1234);
    CHECK(note_obj() == nullptr);
    lv_obj_send_event(fp, LV_EVENT_CANCEL, nullptr);
    ui().unload_all();
}

TEST_CASE("OK refused: the new-line key of a one-line field is OK - refused, the keyboard stays and the band says why (#646)")
{
    Runtime rt;
    Tag* n = rt.tag("n", TagType::Int, 80, 20, 120);
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "text_display", "input": true, "bind": "n", "x": 10, "y": 10, "w": 160, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* field = lv_obj_get_child(s, 0);
    REQUIRE(lv_textarea_get_one_line(field));
    finger.tap(field, rt);
    REQUIRE(shown(kb));
    REQUIRE(lv_keyboard_get_textarea(kb) == field);
    REQUIRE_FALSE(keys_with(kb, LV_SYMBOL_NEW_LINE).empty());
    lv_textarea_set_text(field, "130");
    key(kb, LV_SYMBOL_NEW_LINE);
    CHECK(shown(kb));
    CHECK(lv_keyboard_get_textarea(kb) == field);
    CHECK(ta_text(field) == "130");
    CHECK(keyboard_band_text(kb, 2).find("Not written: out of range") != std::string::npos);
    CHECK(n->get_number() == 80);
    CHECK(note_obj() == nullptr);
    // a value in range: written, and the keyboard closes as at OK
    lv_textarea_set_text(field, "90");
    key(kb, LV_SYMBOL_NEW_LINE);
    CHECK(n->get_number() == 90);
    CHECK_FALSE(shown(kb));
    ui().unload_all();
}

TEST_CASE("OK refused: Enter from a hardware keyboard (the field alone) is a note by the field, as before")
{
    Flow f;
    lv_textarea_set_text(f.field, "130");
    send(f.field, LV_EVENT_READY);
    CHECK_FALSE(shown(f.kb));
    CHECK(ta_text(f.field) == "80");
    CHECK(f.flow->get_number() == 80);
    CHECK(note().find("Not written: out of range") == 0);
}

TEST_CASE("OK refused: a write the tag refuses later than the value check closes the keyboard, as before")
{
    Runtime rt;
    Tag* h = rt.tag("sys.health.cpu", TagType::Float, 5);        // (reported by the runtime: refused at the tag step)
    Finger finger;
    lv_obj_t* s = show(J(R"json([
        { "type": "numeric_display", "bind": "sys.health.cpu", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* field = lv_obj_get_child(s, 0);
    finger.tap(field, rt);
    REQUIRE(shown(kb));
    type(kb, "7");
    ok(kb);
    CHECK_FALSE(shown(kb));
    CHECK_FALSE(shown(keyboard_band(kb)));
    CHECK(ta_text(field) == "5");
    CHECK(h->get_number() == 5);
    ui().unload_all();
}

} // TEST_SUITE

// ---- the shift key: one capital, a double tap locks ----
namespace {
const std::string kShift = "\xE2\x87\xA7";
struct Typing {
    Runtime rt;
    lv_obj_t *s = nullptr, *a = nullptr, *b = nullptr, *kb = nullptr;
    explicit Typing(bool accents = false)
    {
        if(accents) set_font_file((hmltest::source_dir() / "tools" / "designer" / "fonts" / "NotoSans-subset.ttf").generic_string());
        rt.tag("na", TagType::String, 0);
        rt.tag("nb", TagType::String, 0);
        s = show(J(R"json([
            { "type": "text_display", "input": true, "bind": "na", "x": 10, "y": 10, "w": 200 },
            { "type": "text_display", "input": true, "bind": "nb", "x": 10, "y": 50, "w": 200 },
            { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "50%" } ])json"));
        a = lv_obj_get_child(s, 0);
        b = lv_obj_get_child(s, 1);
        kb = find_class(s, &lv_keyboard_class);
        REQUIRE(kb);
        open(a);
    }
    ~Typing() { ui().unload_all(); }
    void open(lv_obj_t* field)
    {
        send(field, LV_EVENT_FOCUSED);
        send(field, LV_EVENT_CLICKED);
        REQUIRE(lv_keyboard_get_textarea(kb) == field);
        lv_textarea_set_text(field, "");
    }
    lv_keyboard_mode_t mode() const { return lv_keyboard_get_mode(kb); }
};
} // namespace

TEST_SUITE("usability") {

TEST_CASE("shift: one tap gives one capital")
{
    Typing t;
    REQUIRE(t.mode() == LV_KEYBOARD_MODE_TEXT_LOWER);
    key(t.kb, kShift);
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_UPPER);
    key(t.kb, "Q");
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_LOWER);
    key(t.kb, "w");
    CHECK(ta_text(t.a) == "Qw");
}

TEST_CASE("shift: double tap locks")
{
    Typing t;
    key(t.kb, kShift);
    t.rt.advance(200);
    key(t.kb, kShift);
    key(t.kb, "Q");
    key(t.kb, "W");
    CHECK(ta_text(t.a) == "QW");
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_UPPER);
    key(t.kb, kShift);                                        // (a tap on the lock)
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_LOWER);
    key(t.kb, "e");
    CHECK(ta_text(t.a) == "QWe");
    // the symbols layout and back: small letters
    key(t.kb, kShift);
    key(t.kb, kShift);
    key(t.kb, "1#");
    key(t.kb, "abc");
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_LOWER);
    key(t.kb, "r");
    CHECK(ta_text(t.a) == "QWer");
}

TEST_CASE("shift: two taps 500 ms apart are on then off")
{
    Typing t;
    key(t.kb, kShift);
    t.rt.advance(500);
    key(t.kb, kShift);
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_LOWER);
    key(t.kb, "q");
    CHECK(ta_text(t.a) == "q");
    // a third tap, in turn, starts again
    key(t.kb, kShift);
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_UPPER);
}

TEST_CASE("shift: the accent layouts follow the same rule")
{
    {
        Typing t(true);
        REQUIRE(std::string(keyboard_accents_text()) == "\xC3\xA4\xC3\xA9");
        key(t.kb, kShift);                                    // the letters: capitals, and the key to the capitals with accents
        CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_UPPER);
        key(t.kb, "\xC3\x84\xC3\x89");
        CHECK(t.mode() == LV_KEYBOARD_MODE_USER_2);
        key(t.kb, "\xC3\x9C");                                // Ü: one capital typed, the small ones are back
        CHECK(t.mode() == LV_KEYBOARD_MODE_USER_1);
        key(t.kb, "\xC3\xBC");                                // ü
        CHECK(ta_text(t.a) == "\xC3\x9C\xC3\xBC");
        key(t.kb, kShift);                                    // double tap: locked
        key(t.kb, kShift);
        CHECK(t.mode() == LV_KEYBOARD_MODE_USER_2);
        key(t.kb, "\xC3\x96");
        key(t.kb, "\xC3\x84");
        CHECK(ta_text(t.a) == "\xC3\x9C\xC3\xBC\xC3\x96\xC3\x84");
        CHECK(t.mode() == LV_KEYBOARD_MODE_USER_2);
        key(t.kb, kShift);
        CHECK(t.mode() == LV_KEYBOARD_MODE_USER_1);
        key(t.kb, "abc");                                     // back to the letters, small
        CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_LOWER);
        key(t.kb, "q");
        CHECK(ta_text(t.a) == "\xC3\x9C\xC3\xBC\xC3\x96\xC3\x84q");
    }
    set_font_file("");
}

TEST_CASE("shift: opening another field starts in small letters")
{
    Typing t;
    key(t.kb, kShift);
    key(t.kb, kShift);
    REQUIRE(t.mode() == LV_KEYBOARD_MODE_TEXT_UPPER);
    t.open(t.b);
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_LOWER);
    key(t.kb, "q");
    CHECK(ta_text(t.b) == "q");
    key(t.kb, kShift);                                        // (the old lock is gone: this is the first tap)
    CHECK(t.mode() == LV_KEYBOARD_MODE_TEXT_UPPER);
    key(t.kb, "W");
    key(t.kb, "e");
    CHECK(ta_text(t.b) == "qWe");
}

TEST_CASE("shift: the key shows its state")
{
    Display d(480, 320);
    Typing t;
    t.rt.advance(100);
    const std::vector<uint32_t> at = keys_with(t.kb, kShift);
    REQUIRE(at.size() == 1);
    // the area of the key: the keys of a row share the width of the keyboard by their relative widths
    auto key_pixel = [&](int32_t dx, int32_t dy) {
        lv_obj_update_layout(t.s);
        const lv_area_t k = coords(t.kb);
        const int32_t pad_l = lv_obj_get_style_pad_left(t.kb, LV_PART_MAIN), pad_t = lv_obj_get_style_pad_top(t.kb, LV_PART_MAIN);
        const int32_t gap = lv_obj_get_style_pad_row(t.kb, LV_PART_MAIN);
        const int32_t row_h = (lv_obj_get_content_height(t.kb) - 3 * gap) / 4;
        return pixel(t.s, k.x1 + pad_l + dx, k.y1 + pad_t + (row_h + gap) + dy);          // (row 2, the first key)
    };
    const auto off = key_pixel(2, 2);
    CHECK_FALSE(color_near(off, 0xffffff, 6));
    key(t.kb, kShift);
    t.rt.advance(100);
    CHECK(color_near(key_pixel(2, 2), 0xffffff, 6));          // a white key: one capital
    key(t.kb, kShift);
    t.rt.advance(100);
    CHECK(color_near(key_pixel(2, 2), 0xffffff, 6));          // locked: white too (and a bar under the arrow)
    key(t.kb, kShift);
    t.rt.advance(100);
    CHECK_FALSE(color_near(key_pixel(2, 2), 0xffffff, 6));
}

} // TEST_SUITE
