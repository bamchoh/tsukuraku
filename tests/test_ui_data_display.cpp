// numeric_display / text_display / password_display: purpose-built data displays on top of
// lv_textarea with confirm-on-ready input.
#include <doctest.h>
#include "locale_fmt.hpp"
#include "lvgl_fixture.hpp"
#include "ui.hpp"

#include <memory>
#include <string>

using namespace hml;
using hmltest::Runtime;

namespace {

json J(const char* text) { return json::parse(text); }

bool is_widget(lv_obj_t* o) { return !lv_obj_check_type(o, &lv_dropdownlist_class); }
lv_obj_t* nth(lv_obj_t* parent, int32_t idx)
{
    int32_t seen = 0;
    for(uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t* c = lv_obj_get_child(parent, static_cast<int32_t>(i));
        if(is_widget(c) && seen++ == idx) return c;
    }
    return nullptr;
}

lv_obj_t* build_widgets(const json& widgets)
{
    json scr = { { "name", "s" }, { "children", widgets } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    return s;
}

std::string ta_text(lv_obj_t* ta) { return lv_textarea_get_text(ta); }
// the whole text is highlighted (tap on an input field)
bool selected(lv_obj_t* ta)
{
    lv_obj_t* label = lv_textarea_get_label(ta);
    uint32_t len = static_cast<uint32_t>(std::string(lv_textarea_get_text(ta)).size());   // ASCII in these tests
    return lv_label_get_text_selection_start(label) == 0 && len > 0 &&
           lv_label_get_text_selection_end(label) == len;
}
void send(lv_obj_t* o, lv_event_code_t c) { lv_obj_send_event(o, c, nullptr); }

// Type into an input field the way the keyboard does, then confirm.
void type_and_confirm(lv_obj_t* ta, const char* text)
{
    lv_textarea_set_text(ta, "");
    lv_textarea_add_text(ta, text);
    send(ta, LV_EVENT_READY);
}

} // namespace

TEST_CASE("numeric_display: display only by default")
{
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Float, 42.26);
    rt.tag("i", TagType::Int, 7);
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "numeric_display", "bind": "sp" },
        { "type": "numeric_display", "bind": "sp", "decimals": 1, "unit": " rpm" },
        { "type": "numeric_display", "bind": "sp", "format": "%05.1f" },
        { "type": "numeric_display", "bind": "sp", "decimals": 0, "unit": " %" },
        { "type": "numeric_display", "bind": "sp", "format": "%d", "decimals": 3 },
        { "type": "numeric_display", "bind": "i" },
        { "type": "numeric_display", "bind": { "value": { "tag": "sp", "scale": 10, "format": "%.0f" } }, "decimals": 2 },
        { "type": "numeric_display", "bind": { "value": { "tag": "sp", "scale": 10 } }, "decimals": 2 },
        { "type": "numeric_display", "text": "static" }
    ])json"));

    CHECK(lv_obj_check_type(nth(s, 0), &lv_textarea_class));
    CHECK(ta_text(nth(s, 0)) == "42.26");                   // default rendering of the tag type
    CHECK(ta_text(nth(s, 1)) == "42.3 rpm");
    CHECK(ta_text(nth(s, 2)) == "042.3");
    CHECK(ta_text(nth(s, 3)) == "42 %");                    // a percent sign in the unit is literal
    CHECK(ta_text(nth(s, 4)) == "42");                      // format wins over decimals
    CHECK(ta_text(nth(s, 5)) == "7");
    CHECK(ta_text(nth(s, 6)) == "423");                     // bind format wins over the widget's decimals (422.6)
    CHECK(ta_text(nth(s, 7)) == "422.60");
    CHECK(ta_text(nth(s, 8)) == "static");

    SUBCASE("not interactive") {
        lv_obj_t* d = nth(s, 1);
        CHECK_FALSE(lv_obj_is_clickable(d));
        CHECK_FALSE(lv_obj_is_click_focusable(d));
        CHECK(lv_obj_get_style_opa(d, LV_PART_CURSOR) == LV_OPA_TRANSP);
        CHECK(lv_obj_get_style_text_align(d, LV_PART_MAIN) == LV_TEXT_ALIGN_RIGHT);
        CHECK(lv_textarea_get_one_line(d));
        CHECK(std::string(lv_textarea_get_accepted_chars(d)) == "0123456789.-+");
        // edits never reach the tag
        type_and_confirm(d, "99");
        send(d, LV_EVENT_VALUE_CHANGED);
        send(d, LV_EVENT_DEFOCUSED);
        CHECK(sp->get_number() == doctest::Approx(42.26));
    }
    SUBCASE("follows the tag") {
        sp->set_number(-3.14159, nullptr);
        rt.pump();
        CHECK(ta_text(nth(s, 0)) == "-3.14159");
        CHECK(ta_text(nth(s, 1)) == "-3.1 rpm");
        CHECK(ta_text(nth(s, 7)) == "-31.42");
    }
}

TEST_CASE("numeric_display with input: writes on confirmation, clamps, reverts on cancel")
{
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Float, 10);
    Tag* lim = rt.tag("lim", TagType::Int, 5, 0, 50);
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "numeric_display", "bind": "sp", "input": true, "decimals": 1, "unit": " rpm", "min": 0, "max": 100 },
        { "type": "numeric_display", "bind": { "value": { "tag": "sp", "scale": 10, "offset": 5 } }, "input": true, "decimals": 0 },
        { "type": "numeric_display", "bind": "lim", "input": true },
        { "type": "numeric_display", "bind": { "value": { "tag": "sp", "two_way": false } }, "input": true }
    ])json"));
    lv_obj_t* in = nth(s, 0);
    CHECK(lv_obj_is_clickable(in));
    CHECK(hml::ui_number_pad(in));
    CHECK(ta_text(in) == "10.0 rpm");

    SUBCASE("typing alone does not write, READY does, and the text is normalised") {
        lv_textarea_set_text(in, "");
        lv_textarea_add_text(in, "42.26");
        send(in, LV_EVENT_VALUE_CHANGED);
        CHECK(sp->get_number() == doctest::Approx(10));
        send(in, LV_EVENT_READY);
        CHECK(sp->get_number() == doctest::Approx(42.26));
        CHECK(ta_text(in) == "42.3 rpm");
        rt.pump();
        CHECK(ta_text(nth(s, 1)) == "428");                  // 42.26 * 10 + 5 = 427.6
    }
    SUBCASE("losing the focus cancels: what was typed is not written, the tag is shown again, a note says so (review 4 SAF8)") {
        // (it confirmed: "9" on the way to "950" went to the PLC when the operator touched anything else)
        type_and_confirm(in, "7");
        CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
        send(in, LV_EVENT_FOCUSED);
        lv_textarea_set_text(in, "8");
        send(in, LV_EVENT_DEFOCUSED);
        CHECK(sp->get_number() == doctest::Approx(7));
        CHECK(ta_text(in) == "7.0 rpm");
        REQUIRE(lv_obj_get_child_count(lv_layer_top()) >= 1);
        CHECK(std::string(lv_label_get_text(lv_obj_get_child(lv_layer_top(), -1))).find("Not written") != std::string::npos);
        rt.advance(4500);
        CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
        // nothing typed: leaving says nothing
        send(in, LV_EVENT_FOCUSED);
        send(in, LV_EVENT_DEFOCUSED);
        CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
        // the same for every kind of field that is confirmed: a text, a scaled value
        lv_obj_t* scaled = nth(s, 1);
        send(scaled, LV_EVENT_FOCUSED);
        lv_textarea_set_text(scaled, "505");
        send(scaled, LV_EVENT_DEFOCUSED);
        CHECK(sp->get_number() == doctest::Approx(7));
        CHECK(ta_text(scaled) == "75");
    }
    SUBCASE("what is typed must be a number, the whole of it: \"-\" and \".\" wrote 0, \"1.2.3\" wrote 1.2 (review 4 SAF9)") {
        for(const char* bad : { "-", ".", "+", "-.", "1.2.3", "1-2", "5..", "--5", "+-" }) {
            CAPTURE(bad);
            for(lv_obj_t* field : { in, nth(s, 1), nth(s, 2) }) {
                type_and_confirm(field, bad);
                CHECK(sp->get_number() == doctest::Approx(10));
                CHECK(lim->get_number() == 5);
                REQUIRE(lv_obj_get_child_count(lv_layer_top()) >= 1);
                const std::string note = lv_label_get_text(lv_obj_get_child(lv_layer_top(), -1));
                CHECK(note.find("not a number") != std::string::npos);
                CHECK(note.find(bad) != std::string::npos);
            }
            CHECK(ta_text(in) == "10.0 rpm");                    // the tag again
        }
        type_and_confirm(in, "-0");                              // a number: written, and the note goes
        CHECK(sp->get_number() == doctest::Approx(0));
        CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
        type_and_confirm(in, ".5");
        CHECK(sp->get_number() == doctest::Approx(0.5));
    }
    SUBCASE("cancel restores the tag value") {
        lv_textarea_set_text(in, "999");
        send(in, LV_EVENT_CANCEL);
        CHECK(sp->get_number() == doctest::Approx(10));
        CHECK(ta_text(in) == "10.0 rpm");
    }
    SUBCASE("a value out of min / max is not written: the field shows the tag again and a red note the range (review 3 U2)") {
        type_and_confirm(in, "150");
        CHECK(sp->get_number() == doctest::Approx(10));
        CHECK(ta_text(in) == "10.0 rpm");
        REQUIRE(lv_obj_get_child_count(lv_layer_top()) >= 1);
        const std::string note = lv_label_get_text(lv_obj_get_child(lv_layer_top(), -1));
        CHECK(note.find("out of range") != std::string::npos);
        CHECK(note.find("0 - 100") != std::string::npos);
        type_and_confirm(in, "-5");
        CHECK(sp->get_number() == doctest::Approx(10));
        type_and_confirm(in, "100");                         // the limit itself is fine
        CHECK(sp->get_number() == doctest::Approx(100));
        rt.advance(4500);                                    // the note goes by itself
        CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
    }
    SUBCASE("focusing selects the whole value; the first key replaces it; confirming untouched keeps it") {
        send(in, LV_EVENT_FOCUSED);
        CHECK(ta_text(in) == "10.0 rpm");                       // kept, highlighted
        CHECK(selected(in));
        send(in, LV_EVENT_READY);
        CHECK(sp->get_number() == doctest::Approx(10));
        CHECK(ta_text(in) == "10.0 rpm");
        CHECK_FALSE(selected(in));
        send(in, LV_EVENT_FOCUSED);
        send(in, LV_EVENT_DEFOCUSED);
        CHECK(sp->get_number() == doctest::Approx(10));
        CHECK(ta_text(in) == "10.0 rpm");
        send(in, LV_EVENT_FOCUSED);
        lv_textarea_add_text(in, "3");
        CHECK(ta_text(in) == "3");                              // replaced the selection
        CHECK_FALSE(selected(in));
        lv_textarea_add_text(in, "5");
        CHECK(ta_text(in) == "35");                             // further keys append
        send(in, LV_EVENT_READY);
        CHECK(sp->get_number() == doctest::Approx(35));
    }
    SUBCASE("backspace on a selected value deletes the selection") {
        send(in, LV_EVENT_FOCUSED);
        lv_textarea_delete_char(in);
        CHECK(ta_text(in) == "");
        CHECK_FALSE(selected(in));
        lv_textarea_add_text(in, "12");
        CHECK(ta_text(in) == "12");
        lv_textarea_delete_char(in);                            // no selection any more: normal backspace
        CHECK(ta_text(in) == "1");
        send(in, LV_EVENT_READY);
        CHECK(sp->get_number() == doctest::Approx(1));
    }
    SUBCASE("accepted characters filter the keyboard input") {
        lv_textarea_set_text(in, "");
        lv_textarea_add_text(in, "1a2b.5");
        CHECK(ta_text(in) == "12.5");
    }
    SUBCASE("scale / offset are inverted on write") {
        lv_obj_t* scaled = nth(s, 1);
        type_and_confirm(scaled, "105");                     // (105 - 5) / 10
        CHECK(sp->get_number() == doctest::Approx(10));
        type_and_confirm(scaled, "255");
        CHECK(sp->get_number() == doctest::Approx(25));
        rt.pump();
        CHECK(ta_text(in) == "25.0 rpm");
    }
    SUBCASE("the tag's own limits apply; a fraction for an int tag is not rounded but refused (#423)") {
        lv_obj_t* li = nth(s, 2);
        type_and_confirm(li, "12.7");                        // (was written as 13)
        CHECK(lim->get_number() == doctest::Approx(5));
        CHECK(ta_text(li) == "5");
        type_and_confirm(li, "13");
        CHECK(lim->get_number() == doctest::Approx(13));
        CHECK(ta_text(li) == "13");
        type_and_confirm(li, "80");                          // out of the tag's limits: not written
        CHECK(lim->get_number() == doctest::Approx(13));
        CHECK(ta_text(li) == "13");
    }
    SUBCASE("an explicit two_way:false in the bind keeps it read-only even with input") {
        type_and_confirm(nth(s, 3), "77");
        CHECK(sp->get_number() == doctest::Approx(10));
    }
}

TEST_CASE("text_display and password_display")
{
    Runtime rt;
    Tag* op = rt.tag("op", std::string("Alice"));
    Tag* pin = rt.tag("pin", std::string(""));
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "text_display", "bind": "op" },
        { "type": "text_display", "bind": "op", "input": true, "max_length": 6, "placeholder": "name" },
        { "type": "password_display", "bind": "pin", "max_length": 4, "accepted_chars": "0123456789" },
        { "type": "password_display", "bind": "pin", "input": false },
        { "type": "text_display", "bind": { "text": { "tag": "op", "format": "Op: %s" } } }
    ])json"));
    lv_obj_t* ro = nth(s, 0);
    lv_obj_t* in = nth(s, 1);
    lv_obj_t* pw = nth(s, 2);

    CHECK(ta_text(ro) == "Alice");
    CHECK_FALSE(lv_obj_is_clickable(ro));
    CHECK_FALSE(lv_textarea_get_password_mode(ro));
    CHECK(ta_text(nth(s, 4)) == "Op: Alice");

    CHECK(lv_obj_is_clickable(in));
    CHECK_FALSE(hml::ui_number_pad(in));  // text keyboard
    CHECK(std::string(lv_textarea_get_placeholder_text(in)) == "name");
    CHECK(lv_textarea_get_max_length(in) == 6);

    CHECK(lv_textarea_get_password_mode(pw));
    CHECK(lv_obj_is_clickable(pw));      // password fields are inputs by default
    CHECK(lv_textarea_get_max_length(pw) == 4);
    CHECK_FALSE(lv_obj_is_clickable(nth(s, 3)));

    SUBCASE("text input commits on READY only") {
        lv_textarea_set_text(in, "");
        lv_textarea_add_text(in, "Bob");
        send(in, LV_EVENT_VALUE_CHANGED);
        CHECK(op->get().str == "Alice");
        send(in, LV_EVENT_READY);
        CHECK(op->get().str == "Bob");
        rt.pump();
        CHECK(ta_text(ro) == "Bob");
        CHECK(ta_text(nth(s, 4)) == "Op: Bob");
    }
    SUBCASE("cancel reverts the text") {
        lv_textarea_set_text(in, "Zed");
        send(in, LV_EVENT_CANCEL);
        CHECK(ta_text(in) == "Alice");
        CHECK(op->get().str == "Alice");
    }
    SUBCASE("password entry") {
        lv_textarea_add_text(pw, "12x34");
        CHECK(ta_text(pw) == "1234");                        // accepted chars and max_length
        send(pw, LV_EVENT_READY);
        CHECK(pin->get().str == "1234");
        rt.pump();
        CHECK(ta_text(nth(s, 3)) == "1234");                 // the display-only copy follows
    }
}

TEST_CASE("the on-screen keyboard switches to the number pad for numeric inputs")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    rt.tag("t", std::string("x"));
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "numeric_display", "bind": "n", "input": true },
        { "type": "text_display", "bind": "t", "input": true },
        { "type": "numeric_display", "bind": "n" },
        { "type": "keyboard" }
    ])json"));
    lv_obj_t* num = nth(s, 0);
    lv_obj_t* txt = nth(s, 1);
    lv_obj_t* ro = nth(s, 2);
    lv_obj_t* kb = nth(s, 3);
    REQUIRE(lv_obj_check_type(kb, &lv_keyboard_class));

    send(num, LV_EVENT_FOCUSED);                             // a tap focuses, then clicks
    send(num, LV_EVENT_CLICKED);
    CHECK_FALSE(lv_obj_is_hidden(kb));
    CHECK(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER);
    CHECK(ta_text(num) == "1");                              // kept and selected for replacement
    CHECK(selected(num));
    CHECK(lv_keyboard_get_textarea(kb) == num);

    lv_textarea_add_text(num, "5");
    send(num, LV_EVENT_READY);
    CHECK(lv_obj_is_hidden(kb));
    CHECK(tags().find("n")->get_number() == doctest::Approx(5));
    CHECK(ta_text(num) == "5");
    CHECK_FALSE(lv_obj_is_hidden(kb) == false);   // (no re-open for the next field)

    send(txt, LV_EVENT_FOCUSED);
    CHECK_FALSE(lv_obj_is_hidden(kb));
    CHECK(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_TEXT_LOWER);
    send(txt, LV_EVENT_CANCEL);
    CHECK(lv_obj_is_hidden(kb));

    send(ro, LV_EVENT_CLICKED);                              // display-only: no keyboard
    CHECK(lv_obj_is_hidden(kb));
}

TEST_CASE("the keyboard is not larger than a finger needs: the number pad and the letters each have their most; smaller stays")
{
    // (on a 1920x1080 display "100%" x "45%" made a number pad of four keys 480 px wide; the test display is small, so
    // the keyboard asks for more pixels than it shows)
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    rt.tag("t", std::string("x"));
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "numeric_display", "bind": "n", "input": true },
        { "type": "text_display", "bind": "t", "input": true },
        { "type": "keyboard", "align": "bottom_mid", "w": 1400, "h": 700 }
    ])json"));
    lv_obj_t* num = nth(s, 0);
    lv_obj_t* txt = nth(s, 1);
    lv_obj_t* kb = nth(s, 2);
    const float k = std::max(1.0f, static_cast<float>(lv_display_get_dpi(lv_obj_get_display(kb))) / 130.0f);
    // (a large display: on the small one the keys would give up height for the band of the keyboard)
    struct Large {
        Large() { lv_display_set_resolution(hmltest::Lvgl::get().disp, 1920, 1080); }
        ~Large() { lv_display_set_resolution(hmltest::Lvgl::get().disp, 320, 240); }
    };
    auto large = std::make_unique<Large>();
    send(num, LV_EVENT_FOCUSED);
    send(num, LV_EVENT_CLICKED);
    lv_obj_update_layout(s);
    CHECK(lv_obj_get_width(kb) == static_cast<int32_t>(480 * k));
    CHECK(lv_obj_get_height(kb) == static_cast<int32_t>(320 * k));
    send(num, LV_EVENT_CANCEL);
    send(txt, LV_EVENT_FOCUSED);                             // letters: wider than the number pad
    lv_obj_update_layout(s);
    CHECK(lv_obj_get_width(kb) == static_cast<int32_t>(1000 * k));
    CHECK(lv_obj_get_height(kb) == static_cast<int32_t>(340 * k));
    send(txt, LV_EVENT_CANCEL);
    send(num, LV_EVENT_FOCUSED);                             // and back: the number pad's size again
    send(num, LV_EVENT_CLICKED);
    lv_obj_update_layout(s);
    CHECK(lv_obj_get_width(kb) == static_cast<int32_t>(480 * k));
    send(num, LV_EVENT_CANCEL);
    large.reset();

    // what the screen asks for and is smaller is kept ("100%" x "45%" of a small display)
    json scr2 = { { "name", "s2" }, { "children", J(R"json([
        { "type": "numeric_display", "bind": "n", "input": true },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" }
    ])json") } };
    lv_obj_t* s2 = ui().build_screen(scr2, "");
    REQUIRE(s2 != nullptr);
    REQUIRE(ui().show_screen("s2", "none"));
    lv_obj_t* kb2 = nth(s2, 1);
    send(nth(s2, 0), LV_EVENT_FOCUSED);
    send(nth(s2, 0), LV_EVENT_CLICKED);
    lv_obj_update_layout(s2);
    CHECK(lv_obj_get_width(kb2) == lv_obj_get_content_width(s2));
    CHECK(lv_obj_get_height(kb2) == lv_obj_get_content_height(s2) * 45 / 100);
}

TEST_CASE("a keyboard narrower than the screen opens beside the field (right, else left), else below or above it - never over a button or the alarms; its band goes with it")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    int screens = 0;
    // one screen with the field and what else is given; -> where the keyboard opened
    auto open = [&](const char* field, const char* others) {
        const std::string name = "near" + std::to_string(screens++);
        json children = json::array({ J(field) });
        for(const json& o : J(others)) children.push_back(o);
        children.push_back(J(R"json({ "type": "keyboard", "align": "bottom_mid", "w": 120, "h": 100 })json"));
        json scr = { { "name", name }, { "children", children } };
        lv_obj_t* s = ui().build_screen(scr, "");
        REQUIRE(s != nullptr);
        REQUIRE(ui().show_screen(name, "none"));
        lv_obj_set_style_pad_all(s, 0, 0);
        lv_obj_t* f = nth(s, 0);
        lv_obj_t* kb = nth(s, static_cast<int32_t>(children.size()) - 1);
        send(f, LV_EVENT_FOCUSED);
        send(f, LV_EVENT_CLICKED);
        lv_obj_update_layout(s);
        // the keys and their band above them: one block
        lv_area_t a, b;
        lv_obj_get_coords(kb, &a);
        REQUIRE(keyboard_band(kb));
        lv_obj_get_coords(keyboard_band(kb), &b);
        CHECK(b.y2 + 1 == a.y1);
        a.y1 = b.y1;
        send(f, LV_EVENT_CANCEL);
        return a;
    };
    const char* small = R"json({ "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 10, "w": 100, "h": 40 })json";
    lv_area_t a = open(small, "[]");                         // room on the right
    CHECK(a.x1 == 118);
    CHECK(a.y1 == 10);
    a = open(R"json({ "type": "numeric_display", "bind": "n", "input": true, "x": 190, "y": 60, "w": 110, "h": 40 })json", "[]");
    CHECK(a.x2 == 190 - 8 - 1);                              // no room on the right: left of it
    CHECK(a.y1 == 60);
    a = open(R"json({ "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 20, "w": 290, "h": 40 })json", "[]");
    CHECK(a.y1 == 60 + 8);                                   // as wide as the screen: below it
    a = open(R"json({ "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 190, "w": 290, "h": 40 })json", "[]");
    CHECK(a.y2 == 190 - 8 - 1);                              // at the bottom: above it
    CHECK(a.x1 >= 0);
    // a stop button right of the field: not covered - below the field instead
    a = open(small, R"json([ { "type": "button", "x": 130, "y": 10, "w": 80, "h": 48, "text": "STOP",
                               "on_click": { "action": "set", "tag": "n", "value": 0 } } ])json");
    CHECK(a.y1 == 50 + 8);
    CHECK(a.x2 < 130);
    // the next field below and a banner below that: right of the field is free - there, covering neither
    a = open(small, R"json([ { "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 60, "w": 100, "h": 40 },
                             { "type": "alarm_banner", "x": 0, "y": 200, "w": 320, "h": 36 } ])json");
    CHECK(a.x1 == 118);
    // every place covers a button: where the screen put it (the bottom edge)
    a = open(small, R"json([ { "type": "button", "x": 112, "y": 0, "w": 208, "h": 240, "on_click": { "action": "set", "tag": "n", "value": 0 } },
                             { "type": "button", "x": 0, "y": 52, "w": 112, "h": 188, "on_click": { "action": "set", "tag": "n", "value": 0 } } ])json");
    CHECK(a.y2 == 240 - 1);
}

namespace {
int key_index(lv_obj_t* kb, const char* symbol)
{
    const char* const* map = lv_buttonmatrix_get_map(kb);
    int idx = 0;
    for(const char* const* k = map; **k != '\0'; k++) {
        if(std::string(*k) == "\n") continue;          // line breaks are not buttons
        if(std::string(*k) == symbol) return idx;
        idx++;
    }
    return -1;
}
} // namespace

static void press_band_close(lv_obj_t* kb)       // the band's close button: the one clickable part of it
{
    lv_obj_t* band = keyboard_band(kb);
    REQUIRE(band);
    for(uint32_t i = 0; i < lv_obj_get_child_count(band); i++) {
        lv_obj_t* c = lv_obj_get_child(band, static_cast<int32_t>(i));
        if(lv_obj_is_clickable(c)) { lv_obj_send_event(c, LV_EVENT_CLICKED, nullptr); return; }
    }
    FAIL("no close button in the band");
}

TEST_CASE("the keyboard has an explicit close key in every layout; it cancels the edit")
{
    Runtime rt;
    Tag* n = rt.tag("n", TagType::Float, 7);
    rt.tag("t", std::string("abc"));
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "numeric_display", "bind": "n", "input": true },
        { "type": "text_display", "bind": "t", "input": true },
        { "type": "keyboard" }
    ])json"));
    lv_obj_t* num = nth(s, 0);
    lv_obj_t* txt = nth(s, 1);
    lv_obj_t* kb = nth(s, 2);

    for(lv_keyboard_mode_t mode : { LV_KEYBOARD_MODE_TEXT_LOWER, LV_KEYBOARD_MODE_TEXT_UPPER, LV_KEYBOARD_MODE_SPECIAL, LV_KEYBOARD_MODE_NUMBER }) {
        CAPTURE(static_cast<int>(mode));
        lv_keyboard_set_mode(kb, mode);
        CHECK(key_index(kb, "Close") < 0);                  // (closing is the band's button)
        CHECK(key_index(kb, LV_SYMBOL_KEYBOARD) < 0);
        CHECK(key_index(kb, keyboard_done_text()) >= 0);
    }

    SUBCASE("number pad: x discards the typed value and hides the keyboard") {
        send(num, LV_EVENT_FOCUSED);
        send(num, LV_EVENT_CLICKED);
        REQUIRE(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER);
        lv_textarea_add_text(num, "99");
        press_band_close(kb);
        CHECK(lv_obj_is_hidden(kb));
        CHECK(n->get_number() == doctest::Approx(7));
        CHECK(ta_text(num) == "7");
    }
    SUBCASE("number pad: the check mark confirms") {
        send(num, LV_EVENT_FOCUSED);
        send(num, LV_EVENT_CLICKED);
        lv_textarea_add_text(num, "42");
        lv_buttonmatrix_set_selected_button(kb, static_cast<uint32_t>(key_index(kb, keyboard_done_text())));
        send(kb, LV_EVENT_VALUE_CHANGED);
        CHECK(lv_obj_is_hidden(kb));
        CHECK(n->get_number() == doctest::Approx(42));
    }
    SUBCASE("text keyboard: x restores the text") {
        send(txt, LV_EVENT_FOCUSED);
        send(txt, LV_EVENT_CLICKED);
        REQUIRE(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_textarea_add_text(txt, "zzz");
        press_band_close(kb);
        CHECK(lv_obj_is_hidden(kb));
        CHECK(ta_text(txt) == "abc");
    }
}

namespace {
// Scripted pointer: the test sets the state, LVGL reads it on every timer handler run.
struct ScriptedPointer {
    lv_indev_t* indev = nullptr;
    lv_point_t  point{ 0, 0 };
    bool        pressed = false;
    static void read(lv_indev_t* i, lv_indev_data_t* d)
    {
        auto* self = static_cast<ScriptedPointer*>(lv_indev_get_user_data(i));
        d->point = self->point;
        d->state = self->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    }
    ScriptedPointer()
    {
        indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, &ScriptedPointer::read);
        lv_indev_set_user_data(indev, this);
    }
    ~ScriptedPointer() { lv_indev_delete(indev); }
    void press(int32_t x, int32_t y, Runtime& rt) { point = { x, y }; pressed = true; rt.advance(60, 10); }
    void move(int32_t x, int32_t y, Runtime& rt) { point = { x, y }; rt.advance(60, 10); }
    void release(Runtime& rt) { pressed = false; rt.advance(60, 10); }
};
} // namespace

TEST_CASE("touch: a scroll gesture over an input field neither opens the keyboard nor clears it")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 42);
    rt.tag("t", std::string("hello"));
    // a scrollable list taller than the 240 px display, inputs near the top
    json children = json::array();
    for(int i = 0; i < 3; i++) children.push_back(json{ { "type", "label" }, { "text", "head " + std::to_string(i) }, { "h", 30 } });
    children.push_back(json{ { "type", "numeric_display" }, { "bind", "n" }, { "input", true }, { "w", 200 }, { "h", 40 } });
    children.push_back(json{ { "type", "text_display" }, { "bind", "t" }, { "input", true }, { "w", 200 }, { "h", 40 } });
    for(int i = 0; i < 12; i++) children.push_back(json{ { "type", "label" }, { "text", "filler " + std::to_string(i) }, { "h", 40 } });
    json scr = { { "name", "s" }, { "children", json::array({
        json{ { "type", "panel" }, { "x", 0 }, { "y", 0 }, { "w", 320 }, { "h", 240 }, { "flex", "column" }, { "style", { { "pad", 10 }, { "pad_row", 6 } } }, { "children", children } },
        json{ { "type", "keyboard" }, { "align", "bottom_mid" }, { "w", "100%" }, { "h", 60 } },   // small: must not cover the inputs
    }) } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s);
    REQUIRE(ui().show_screen("s", "none"));
    lv_obj_t* list = nth(s, 0);
    lv_obj_t* num = nth(list, 3);
    lv_obj_t* kb = nth(s, 1);
    rt.advance(50);
    lv_obj_update_layout(s);
    REQUIRE(lv_obj_is_hidden(kb));
    REQUIRE(ta_text(num) == "42");

    ScriptedPointer ptr;
    lv_area_t a;
    lv_obj_get_coords(num, &a);
    const int32_t cx = (a.x1 + a.x2) / 2, cy = (a.y1 + a.y2) / 2;

    SUBCASE("press, drag far enough to scroll, release") {
        int32_t before = lv_obj_get_scroll_y(list);
        ptr.press(cx, cy, rt);
        ptr.move(cx, cy - 25, rt);
        ptr.move(cx, cy - 60, rt);
        ptr.release(rt);
        CHECK(lv_obj_get_scroll_y(list) > before);               // the list scrolled
        CHECK(lv_obj_is_hidden(kb));          // no keyboard
        CHECK(ta_text(num) == "42");                             // text untouched
        // the field kept the focus; once it is back in view a tap starts editing as usual
        rt.advance(800);                                         // let the scroll momentum settle
        lv_obj_scroll_to_view(num, LV_ANIM_OFF);
        rt.advance(50);
        lv_obj_get_coords(num, &a);
        ptr.press((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, rt);
        ptr.release(rt);
        CHECK_FALSE(lv_obj_is_hidden(kb));
        CHECK(ta_text(num) == "42");
        CHECK(selected(num));
    }
    SUBCASE("press on the field, slide sideways off it, release: nothing happens") {
        ptr.press(cx, cy, rt);
        ptr.move(cx + 60, cy, rt);                               // the list does not scroll horizontally
        ptr.move(a.x2 + 60, cy, rt);                             // now outside the field
        ptr.release(rt);
        CHECK(lv_obj_is_hidden(kb));
        CHECK(ta_text(num) == "42");
        // the next real tap works
        ptr.press(cx, cy, rt);
        ptr.release(rt);
        CHECK_FALSE(lv_obj_is_hidden(kb));
        CHECK(ta_text(num) == "42");
        CHECK(selected(num));
    }
    SUBCASE("press, slide along the field without scrolling, release on it: not a tap") {
        ptr.press(a.x1 + 10, cy, rt);
        ptr.move(a.x2 - 10, cy, rt);                             // horizontal: the list does not scroll
        ptr.release(rt);
        CHECK(lv_obj_is_hidden(kb));
        CHECK_FALSE(selected(num));
        ptr.press(cx, cy, rt);                                   // slide off and back onto the press point
        ptr.move(a.x2 + 40, cy, rt);
        ptr.move(cx, cy, rt);
        ptr.release(rt);
        CHECK(lv_obj_is_hidden(kb));
        CHECK_FALSE(selected(num));
    }
    SUBCASE("a few pixels of jitter while pressed is still a tap") {
        ptr.press(cx, cy, rt);
        ptr.move(cx + 4, cy - 3, rt);
        ptr.release(rt);
        CHECK_FALSE(lv_obj_is_hidden(kb));
        CHECK(selected(num));
    }
    SUBCASE("a plain tap opens the keyboard and clears the field") {
        ptr.press(cx, cy, rt);
        ptr.release(rt);
        CHECK_FALSE(lv_obj_is_hidden(kb));
        CHECK(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER);
        CHECK(ta_text(num) == "42");
        CHECK(selected(num));
        // the first key replaces the selected value; a second tap does not reselect what was typed
        lv_textarea_add_text(num, "7");
        CHECK(ta_text(num) == "7");
        ptr.press(cx, cy, rt);
        ptr.release(rt);
        CHECK(ta_text(num) == "7");
        lv_obj_send_event(num, LV_EVENT_READY, nullptr);
        CHECK(tags().find("n")->get_number() == doctest::Approx(7));
    }
}

TEST_CASE("touch: a field whose text is taller than its box still lets the list scroll")
{
    // A big font (or a font file with tall lines, e.g. Japanese) in a low field: the text overflows the
    // box by a few pixels. The field must not take the vertical drag for itself (LVGL 9.6 does not
    // pass it on to the list then): one line of a value only scrolls sideways.
    Runtime rt;
    rt.tag("n", TagType::Float, 42);
    json children = json::array();
    for(int i = 0; i < 2; i++) children.push_back(json{ { "type", "label" }, { "text", "head " + std::to_string(i) }, { "h", 30 } });
    children.push_back(json{ { "type", "numeric_display" }, { "bind", "n" }, { "input", true }, { "w", 200 }, { "h", 40 }, { "style", { { "font", 28 } } } });
    children.push_back(json{ { "type", "textarea" }, { "text", "abc" }, { "w", 200 }, { "h", 40 }, { "style", { { "font", 28 } } } });
    for(int i = 0; i < 12; i++) children.push_back(json{ { "type", "label" }, { "text", "filler " + std::to_string(i) }, { "h", 40 } });
    json scr = { { "name", "s" }, { "children", json::array({
        json{ { "type", "panel" }, { "x", 0 }, { "y", 0 }, { "w", 320 }, { "h", 240 }, { "flex", "column" }, { "style", { { "pad", 10 }, { "pad_row", 6 } } }, { "children", children } },
    }) } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s);
    REQUIRE(ui().show_screen("s", "none"));
    lv_obj_t* list = nth(s, 0);
    rt.advance(50);
    lv_obj_update_layout(s);

    ScriptedPointer ptr;
    for(int idx : { 2, 3 }) {
        CAPTURE(idx);
        lv_obj_t* field = nth(list, idx);
        // the case this is about: the text does not fit the box (a data display then takes less padding, the
        // line fills its inside exactly)
        REQUIRE(lv_obj_get_height(lv_textarea_get_label(field)) >= lv_obj_get_content_height(field));
        lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);
        rt.advance(50);
        lv_area_t a;
        lv_obj_get_coords(field, &a);
        const int32_t cx = (a.x1 + a.x2) / 2, cy = (a.y1 + a.y2) / 2;
        ptr.press(cx, cy, rt);
        ptr.move(cx, cy - 25, rt);
        ptr.move(cx, cy - 60, rt);
        ptr.release(rt);
        CHECK(lv_obj_get_scroll_y(list) > 0);                    // the list scrolled
        rt.advance(800);                                         // let the scroll momentum settle
    }
}

TEST_CASE("the keyboard stays at its edge when it covers the field: its band shows the field")
{
    Runtime rt;
    rt.tag("a", TagType::Float, 1);
    rt.tag("b", TagType::Float, 2);
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "numeric_display", "bind": "a", "input": true, "x": 10, "y": 10, "w": 120, "h": 30 },
        { "type": "numeric_display", "bind": "b", "input": true, "x": 10, "y": 200, "w": 120, "h": 30 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 120 }
    ])json"));
    lv_obj_t* bottom_field = nth(s, 1);
    lv_obj_t* kb = nth(s, 2);
    lv_obj_update_layout(s);

    send(bottom_field, LV_EVENT_CLICKED);                      // display is 240 high: y 200..230 is under a 120 px keyboard
    CHECK_FALSE(lv_obj_is_hidden(kb));
    CHECK(lv_obj_get_style_align(kb, LV_PART_MAIN) == LV_ALIGN_BOTTOM_MID);   // (it moved to the top edge before the band)
    CHECK(keyboard_band_text(kb, 1) == "2");
    send(bottom_field, LV_EVENT_CANCEL);
}

TEST_CASE("the band of the keyboard shows the typed text; a password as stars")
{
    Runtime rt;
    rt.tag("t", std::string("abc"));
    rt.tag("p", std::string(""));
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "text_display", "bind": "t", "input": true, "x": 10, "y": 100, "w": 200, "h": 40 },
        { "type": "password_display", "bind": "p", "x": 10, "y": 100, "w": 200, "h": 40, "hidden": true },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 160 }
    ])json"));
    lv_obj_t* field = nth(s, 0);
    lv_obj_t* kb = nth(s, 2);
    lv_obj_update_layout(s);
    uint32_t children_before = lv_obj_get_child_count(s);

    send(field, LV_EVENT_FOCUSED);                             // a tap: focus, then click
    send(field, LV_EVENT_CLICKED);
    CHECK_FALSE(lv_obj_is_hidden(kb));
    REQUIRE(lv_obj_get_child_count(s) == children_before + 2); // the band was made (and the shade around the keyboard, #385)
    lv_obj_t* band = keyboard_band(kb);
    REQUIRE(band);
    CHECK(lv_obj_get_child(s, -1) == band);                    // (over the keyboard, which is over the shade)
    CHECK_FALSE(lv_obj_is_hidden(band));
    CHECK(keyboard_band_text(kb, 1) == "abc");                 // the (selected) current value

    lv_textarea_add_text(field, "xy");
    CHECK(keyboard_band_text(kb, 1) == "xy");
    lv_area_t kbnd, ka;
    lv_obj_update_layout(s);
    lv_obj_get_coords(band, &kbnd);
    lv_obj_get_coords(kb, &ka);
    CHECK(kbnd.y2 + 1 == ka.y1);                               // sits right above the bottom keyboard

    send(field, LV_EVENT_READY);
    CHECK(lv_obj_is_hidden(kb));
    CHECK(lv_obj_is_hidden(band));
    CHECK(lv_obj_get_child_count(s) == children_before + 2);  // reused, not made again

    // password fields: stars only
    lv_obj_t* pw = nth(s, 1);
    lv_obj_set_hidden(pw, false);
    send(pw, LV_EVENT_FOCUSED);
    send(pw, LV_EVENT_CLICKED);
    lv_textarea_add_text(pw, "1234");
    CHECK(keyboard_band_text(kb, 1) == "****");
    send(pw, LV_EVENT_CANCEL);
}

TEST_CASE("plain textarea keeps writing on every change")
{
    Runtime rt;
    Tag* t = rt.tag("t", std::string(""));
    lv_obj_t* s = build_widgets(J(R"json([ { "type": "textarea", "bind": "t" } ])json"));
    lv_obj_t* ta = nth(s, 0);
    lv_textarea_add_text(ta, "a");
    CHECK(t->get().str == "a");                              // LVGL sends VALUE_CHANGED itself
}

TEST_CASE("keyboard: letters with accents are offered when the font of the project has them")
{
    Runtime rt;
    rt.tag("name", TagType::String, 0);
    const json scr = json::parse(R"json({ "name": "k", "children": [
        { "type": "text_display", "input": true, "bind": "name", "x": 10, "y": 10, "w": 200 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "50%" } ] })json");
    auto key = [](lv_obj_t* kb, const char* text) {
        const char* const* map = lv_buttonmatrix_get_map(kb);
        int id = 0;
        for(int i = 0; map[i][0] != '\0'; i++) {
            if(std::strcmp(map[i], "\n") == 0) continue;
            if(std::strcmp(map[i], text) == 0) return id;
            id++;
        }
        return -1;
    };
    auto find_keyboard = [](lv_obj_t* scr) -> lv_obj_t* {
        for(uint32_t i = 0; i < lv_obj_get_child_count(scr); i++)
            if(lv_obj_check_type(lv_obj_get_child(scr, static_cast<int32_t>(i)), &lv_keyboard_class)) return lv_obj_get_child(scr, static_cast<int32_t>(i));
        return nullptr;
    };

    SUBCASE("the built-in font has no accents: no such key")
    {
        set_font_file("");
        REQUIRE(ui().build_screen(scr, ""));
        REQUIRE(ui().show_screen("k", "none"));
        lv_obj_t* kb = find_keyboard(lv_screen_active());
        REQUIRE(kb);
        CHECK(std::string(keyboard_accents_text()).empty());
        CHECK(key(kb, "\xC3\xA4\xC3\xA9") < 0);
    }
    SUBCASE("with the font for European languages: a key that leads to two more layouts")
    {
        set_font_file((hmltest::source_dir() / "tools" / "designer" / "fonts" / "NotoSans-subset.ttf").generic_string());
        REQUIRE(ui().build_screen(scr, ""));
        REQUIRE(ui().show_screen("k", "none"));
        lv_obj_t* kb = find_keyboard(lv_screen_active());
        REQUIRE(kb);
        REQUIRE(std::string(keyboard_accents_text()) == "\xC3\xA4\xC3\xA9");
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
        const int acc = key(kb, keyboard_accents_text());
        REQUIRE(acc >= 0);
        CHECK(key(kb, "q") >= 0);                                 // (the letters are still there)
        // pressing it shows the small letters with accents, and types nothing
        lv_buttonmatrix_set_selected_button(kb, static_cast<uint32_t>(acc));
        lv_obj_send_event(kb, LV_EVENT_VALUE_CHANGED, nullptr);
        CHECK(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_USER_1);
        CHECK(key(kb, "\xC3\xBC") >= 0);                          // ü
        CHECK(key(kb, "\xC3\x9F") >= 0);                          // ß
        CHECK(key(kb, "q") < 0);
        // the capitals, and back to the letters
        lv_buttonmatrix_set_selected_button(kb, static_cast<uint32_t>(key(kb, "\xE2\x87\xA7")));      // (the shift key: the capitals)
        lv_obj_send_event(kb, LV_EVENT_VALUE_CHANGED, nullptr);
        CHECK(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_USER_2);
        CHECK(key(kb, "\xC3\x9C") >= 0);                          // Ü
        lv_buttonmatrix_set_selected_button(kb, static_cast<uint32_t>(key(kb, "abc")));
        lv_obj_send_event(kb, LV_EVENT_VALUE_CHANGED, nullptr);
        CHECK(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_TEXT_LOWER);
        CHECK(key(kb, "q") >= 0);
    }
    ui().unload_all();
    set_font_file("");
}

TEST_CASE("locale: dates and numbers as the operator reads and types them; what is stored is unchanged")
{
    // the functions
    set_display_locale(nullptr);
    CHECK(local_time_text("2026-11-28 15:50:00") == "2026-11-28 15:50:00");
    CHECK(local_number_text("12.5 C") == "12.5 C");
    {
        const json de = { { "date", "dmy" }, { "decimal", "," } };
        set_display_locale(&de);
        CHECK(local_time_text("2026-11-28 15:50:00") == "28.11.2026 15:50:00");
        CHECK(local_time_text("2026-11-28") == "28.11.2026");
        CHECK(local_time_text("11-28 15:50:00") == "28.11. 15:50:00");       // (a list: without the year)
        CHECK(local_time_text("15:50:00") == "15:50:00");
        CHECK(local_time_text("pump_1") == "pump_1");
        CHECK(local_number_text("12.5 C") == "12,5 C");
        CHECK(local_number_text("-0.25") == "-0,25");
        CHECK(local_number_text("100") == "100");
        CHECK(local_number_text("v1.2.3") == "v1,2.3");                      // (only meant for numbers: one sign)
        CHECK(local_number_text("ok.") == "ok.");
        CHECK(plain_number_text("12,5") == "12.5");
        CHECK(plain_number_text("-7") == "-7");
        const json us = { { "date", "mdy" } };
        set_display_locale(&us);
        CHECK(local_time_text("2026-11-28 15:50:00") == "11/28/2026 15:50:00");
        CHECK(local_time_text("11-28 15:50") == "11/28 15:50");
        CHECK(local_number_text("12.5") == "12.5");
    }

    // on a screen: a decimal comma is shown, typed and read; the tag holds the number
    const json de = { { "date", "dmy" }, { "decimal", "," } };
    set_display_locale(&de);
    {
        Runtime rt;
        Tag* sp = rt.tag("sp", TagType::Float, 10);
        rt.tag("name", TagType::String, 0)->set_string("v1.2", nullptr);
        lv_obj_t* s = build_widgets(J(R"json([
            { "type": "numeric_display", "bind": "sp", "input": true, "decimals": 1, "unit": " rpm", "min": 0, "max": 100 },
            { "type": "label", "bind": { "text": { "tag": "sp", "format": "%.2f bar" } } },
            { "type": "label", "bind": "name" }
        ])json"));
        rt.pump();
        lv_obj_t* in = nth(s, 0);
        CHECK(ta_text(in) == "10,0 rpm");
        CHECK(std::string(lv_label_get_text(nth(s, 1))) == "10,00 bar");
        CHECK(std::string(lv_label_get_text(nth(s, 2))) == "v1.2");            // (a text is not a number)
        type_and_confirm(in, "42,26");
        CHECK(sp->get_number() == doctest::Approx(42.26));
        CHECK(ta_text(in) == "42,3 rpm");
        type_and_confirm(in, "7.5");                                        // (a point is still read)
        CHECK(sp->get_number() == doctest::Approx(7.5));
        rt.pump();
        CHECK(std::string(lv_label_get_text(nth(s, 1))) == "7,50 bar");
        CHECK(sp->get().format() == "7.5");                                 // what is stored and passed on: as before
    }
    set_display_locale(nullptr);
}

TEST_CASE("the band of the keyboard names the field when it sits in a row with its name")
{
    // (on 480x320 the keyboard hides the field and its name: which one is typed into?)
    Runtime rt;
    rt.tag("to", std::string("a@b"));
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "label", "text": "Not this", "x": 0, "y": 0 },
        { "type": "panel", "x": 0, "y": 100, "w": 300, "h": 50, "flex": "row", "children": [
            { "type": "label", "text": "Recipients" },
            { "type": "text_display", "bind": "to", "input": true, "w": 150, "h": 40 } ] },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 160 }
    ])json"));
    lv_obj_t* field = lv_obj_get_child(nth(s, 1), 1);
    lv_obj_t* kb = nth(s, 2);
    lv_obj_update_layout(s);
    send(field, LV_EVENT_FOCUSED);
    send(field, LV_EVENT_CLICKED);
    CHECK(keyboard_band_text(kb, 0) == "Recipients");
    CHECK(keyboard_band_text(kb, 1) == "a@b");
    send(field, LV_EVENT_CANCEL);
}

TEST_CASE("a screen with a field to type into and no keyboard is given one")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    auto keyboards = [](lv_obj_t* scr) {
        int k = 0;
        for(uint32_t i = 0; i < lv_obj_get_child_count(scr); i++)
            if(lv_obj_check_type(lv_obj_get_child(scr, static_cast<int32_t>(i)), &lv_keyboard_class)) k++;
        return k;
    };
    SUBCASE("an input and no keyboard: the number pad comes up on a tap")
    {
        lv_obj_t* s = build_widgets(J(R"json([ { "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 10, "w": 120, "h": 40 } ])json"));
        REQUIRE(keyboards(s) == 1);
        lv_obj_t* num = nth(s, 0);
        lv_obj_t* kb = lv_obj_get_child(s, -1);
        CHECK(lv_obj_is_hidden(kb));
        send(num, LV_EVENT_FOCUSED);
        send(num, LV_EVENT_CLICKED);
        CHECK_FALSE(lv_obj_is_hidden(kb));
        CHECK(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER);
        lv_textarea_add_text(num, "5");
        send(num, LV_EVENT_READY);
        CHECK(tags().find("n")->get_number() == doctest::Approx(5));
    }
    SUBCASE("a keyboard of its own: no second one")
    {
        lv_obj_t* s = build_widgets(J(R"json([ { "type": "numeric_display", "bind": "n", "input": true }, { "type": "keyboard" } ])json"));
        CHECK(keyboards(s) == 1);
    }
    SUBCASE("display only: no keyboard")
    {
        lv_obj_t* s = build_widgets(J(R"json([ { "type": "numeric_display", "bind": "n" } ])json"));
        CHECK(keyboards(s) == 0);
    }
}

TEST_CASE("a keyboard on a flex screen comes up at the bottom of the display, not after the last widget")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    int k = 0;
    for(const char* placed : { "", R"json(, { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" })json" }) {
        CAPTURE(placed);
        const std::string name = "s" + std::to_string(k++);
        const std::string kids = std::string(R"json([ { "type": "label", "text": "a", "h": 200 }, { "type": "label", "text": "b", "h": 200 },
            { "type": "numeric_display", "bind": "n", "input": true, "w": 120, "h": 40 })json") + placed + " ]";
        json scr = { { "name", name }, { "flex", "column" }, { "children", J(kids.c_str()) } };
        lv_obj_t* s = ui().build_screen(scr, "");
        REQUIRE(s != nullptr);
        REQUIRE(ui().show_screen(name, "none"));
        lv_obj_t* kb = lv_obj_get_child(s, -1);
        REQUIRE(lv_obj_check_type(kb, &lv_keyboard_class));
        lv_obj_t* num = nth(s, 2);
        send(num, LV_EVENT_FOCUSED);
        send(num, LV_EVENT_CLICKED);
        REQUIRE_FALSE(lv_obj_is_hidden(kb));
        lv_obj_update_layout(s);
        lv_area_t a;
        lv_obj_get_coords(kb, &a);
        CHECK(a.y2 == lv_obj_get_height(s) - 1);                   // (it was at y 480+, after the field)
        CHECK(a.x1 == 0);
        send(num, LV_EVENT_CANCEL);
    }
}

TEST_CASE("a keyboard placed outside the display comes up inside it")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    // (a long screen: the keyboard below its visible end - floating, it does not scroll into reach)
    lv_obj_t* s = build_widgets(J(R"json([ { "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 10, "w": 120, "h": 40 },
        { "type": "label", "text": "end", "x": 0, "y": 1000 },
        { "type": "keyboard", "align": "top_left", "x": 0, "y": 600, "w": 300, "h": 120 } ])json"));
    lv_obj_t* kb = lv_obj_get_child(s, -1);
    REQUIRE(lv_obj_check_type(kb, &lv_keyboard_class));
    lv_obj_t* num = nth(s, 0);
    for(int round = 0; round < 2; round++) {                       // (and again at the next field: not moved twice)
        CAPTURE(round);
        send(num, LV_EVENT_FOCUSED);
        send(num, LV_EVENT_CLICKED);
        REQUIRE_FALSE(lv_obj_is_hidden(kb));
        lv_obj_update_layout(s);
        lv_area_t a;
        lv_obj_get_coords(kb, &a);
        lv_display_t* d = lv_obj_get_display(kb);
        CHECK(a.y2 == lv_display_get_vertical_resolution(d) - 1);
        CHECK(a.y1 >= 0);
        CHECK(a.x1 == 0);
        send(num, LV_EVENT_CANCEL);
    }
}

TEST_CASE("a keyboard placed outside the display in percent comes up inside it too")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    lv_obj_t* s = build_widgets(J(R"json([ { "type": "numeric_display", "bind": "n", "input": true, "x": 10, "y": 10, "w": 120, "h": 40 },
        { "type": "keyboard", "align": "top_left", "x": 0, "y": "80%", "w": "100%", "h": "45%" } ])json"));
    lv_obj_t* kb = lv_obj_get_child(s, -1);
    REQUIRE(lv_obj_check_type(kb, &lv_keyboard_class));
    send(nth(s, 0), LV_EVENT_FOCUSED);
    send(nth(s, 0), LV_EVENT_CLICKED);
    lv_obj_update_layout(s);
    lv_area_t a;
    lv_obj_get_coords(kb, &a);
    CHECK(a.y2 == lv_display_get_vertical_resolution(lv_obj_get_display(kb)) - 1);
    CHECK(a.y1 >= 0);
    send(nth(s, 0), LV_EVENT_CANCEL);
}

TEST_CASE("a popup with a field to type into is not given a keyboard (its box is too small for one)")
{
    Runtime rt;
    rt.tag("n", TagType::Float, 1);
    json pop = { { "name", "pop" }, { "popup", true }, { "children", json::array({ json{ { "type", "numeric_display" }, { "bind", "n" }, { "input", true } } }) } };
    REQUIRE(ui().build_screen(pop, ""));
    struct Count { int k = 0; } count;
    lv_obj_tree_walk(lv_layer_top(), [](lv_obj_t* o, void* user) {
        if(lv_obj_check_type(o, &lv_keyboard_class)) static_cast<Count*>(user)->k++;
        return LV_OBJ_TREE_WALK_NEXT;
    }, &count);
    CHECK(count.k == 0);
}

TEST_CASE("a numeric display: its line in the middle of the box, its digits of one width")
{
    Runtime rt;
    rt.tag("n", TagType::Int, 1111);
    lv_obj_t* s = build_widgets(J(R"json([
        { "type": "numeric_display", "bind": "n", "x": 10, "y": 10, "w": 200, "h": 60 },
        { "type": "numeric_display", "bind": "n", "x": 10, "y": 80, "w": 200, "h": 36, "style": { "font": 28 } },
        { "type": "text_display", "x": 10, "y": 120, "w": 200, "h": 60, "text": "abc" }
    ])json"));
    REQUIRE(s);
    rt.advance(50);
    lv_obj_update_layout(s);
    for(int i : { 0, 1, 2 }) {
        CAPTURE(i);
        lv_obj_t* field = nth(s, i);
        lv_obj_t* label = lv_textarea_get_label(field);
        lv_area_t f, l;
        lv_obj_get_coords(field, &f);
        lv_obj_get_coords(label, &l);
        // the middle of the line is the middle of the box (within a pixel), the line is not scrolled
        CHECK(std::abs((l.y1 + l.y2) - (f.y1 + f.y2)) <= 2);
        CHECK(lv_obj_get_scroll_y(field) == 0);
    }
    // the digits: "1" as wide as "8" in the font of the numeric display, not in that of the text display
    auto adv = [](const lv_font_t* font, uint32_t c) { lv_font_glyph_dsc_t g{}; lv_font_get_glyph_dsc(font, &g, c, 0); return g.adv_w; };
    const lv_font_t* num = lv_obj_get_style_text_font(nth(s, 0), LV_PART_MAIN);
    CHECK(adv(num, '1') == adv(num, '8'));
    CHECK(adv(num, '1') == adv(num, '0'));
    const lv_font_t* text = lv_obj_get_style_text_font(nth(s, 2), LV_PART_MAIN);
    CHECK(adv(text, '1') < adv(text, '8'));
    CHECK(font_size_of(num) == font_size_of(text));
}
