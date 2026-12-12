// A press beside the open keyboard (number pad or letters) puts it away and discards what was typed - as its "Close"
// key - and goes no further: not to the button under the finger, not its release either. Another input field takes the
// input over. What is around the keyboard is drawn slightly dark while it is open (issue #385).
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "screenshot.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "temp_dir.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

json J(const char* text) { return json::parse(text); }

// Scripted pointer: the test sets the state, LVGL reads it on every timer handler run.
struct Finger {
    lv_indev_t* indev = nullptr;
    lv_point_t  point{ 0, 0 };
    bool        pressed = false;
    static void read(lv_indev_t* i, lv_indev_data_t* d)
    {
        auto* self = static_cast<Finger*>(lv_indev_get_user_data(i));
        d->point = self->point;
        d->state = self->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    }
    Finger()
    {
        indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, &Finger::read);
        lv_indev_set_user_data(indev, this);
    }
    ~Finger() { lv_indev_delete(indev); }
    void press(int32_t x, int32_t y, Runtime& rt) { point = { x, y }; pressed = true; rt.advance(60, 10); }
    void press(lv_obj_t* obj, Runtime& rt)
    {
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        press((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, rt);
    }
    void release(Runtime& rt) { pressed = false; rt.advance(60, 10); }
    void tap(lv_obj_t* obj, Runtime& rt) { press(obj, rt); release(rt); }
    void tap(int32_t x, int32_t y, Runtime& rt) { press(x, y, rt); release(rt); }
};

// The display of the tests in another size, for as long as this lives.
struct Display {
    Display(int32_t w, int32_t h) { lv_display_set_resolution(hmltest::Lvgl::get().disp, w, h); }
    ~Display() { lv_display_set_resolution(hmltest::Lvgl::get().disp, 320, 240); }
};

std::string ta_text(lv_obj_t* ta) { return lv_textarea_get_text(ta); }
// The note beside a field (on the top layer), "" when there is none.
std::string note()
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
        lv_obj_t* c = lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(i));
        if(lv_obj_check_type(c, &lv_label_class) && !lv_obj_is_hidden(c)) return lv_label_get_text(c);
    }
    return "";
}
bool shown(lv_obj_t* o) { return o && !lv_obj_is_hidden(o); }

lv_obj_t* find_class(lv_obj_t* parent, const lv_obj_class_t* cls)
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t* c = lv_obj_get_child(parent, static_cast<int32_t>(i));
        if(lv_obj_check_type(c, cls)) return c;
        if(lv_obj_t* f = find_class(c, cls)) return f;
    }
    return nullptr;
}
// What dims the screen around the keyboard: the one child of the screen that decides itself what a press on it hits.
lv_obj_t* shade_of(lv_obj_t* scr)
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) {
        lv_obj_t* c = lv_obj_get_child(scr, static_cast<int32_t>(i));
        if(lv_obj_is_adv_hittest(c) && lv_obj_get_child_count(c) == 0 && !lv_obj_check_type(c, &lv_keyboard_class)) return c;
    }
    return nullptr;
}

// The picture of the display, as rows of B G R.
struct Picture {
    std::vector<uint8_t> bmp;
    uint32_t w = 0, h = 0, row = 0;
    Picture()
    {
        hmltest::Lvgl& lv = hmltest::Lvgl::get();
        const hmltest::TempDir tmp("hml_test_keypad_shade");
        const std::filesystem::path file = tmp / "shot.bmp";
        REQUIRE(save_screenshot(lv.disp, file.generic_string()));
        { std::ifstream f(file, std::ios::binary); bmp.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); }
        w = static_cast<uint32_t>(lv_display_get_horizontal_resolution(lv.disp));
        h = static_cast<uint32_t>(lv_display_get_vertical_resolution(lv.disp));
        row = (w * 3 + 3) & ~3u;
        REQUIRE(bmp.size() == 54 + row * h);
    }
    // (a BMP is bottom-up unless its height is negative: both are read)
    int green(int32_t x, int32_t y) const
    {
        const int32_t stored = static_cast<int32_t>(bmp[22] | (bmp[23] << 8) | (bmp[24] << 16) | (bmp[25] << 24));
        const uint32_t line = stored < 0 ? static_cast<uint32_t>(y) : h - 1 - static_cast<uint32_t>(y);
        return bmp[54 + line * row + static_cast<uint32_t>(x) * 3 + 1];
    }
};

// A screen of a machine: a set value and a name to type, "Run" (a click), "Jog" (ON while held), the keyboard.
struct Machine {
    Runtime rt;
    Tag *sp, *name, *run, *presses, *releases;
    lv_obj_t *s = nullptr, *f_sp = nullptr, *f_name = nullptr, *b_run = nullptr, *b_jog = nullptr, *kb = nullptr;
    Finger finger;
    explicit Machine(const char* keyboard = R"json({ "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 110 })json")
    {
        sp = rt.tag("sp", TagType::Float, 42);
        name = rt.tag("name", std::string("hello"));
        run = rt.tag("run", TagType::Int, 0);
        presses = rt.tag("presses", TagType::Int, 0);
        releases = rt.tag("releases", TagType::Int, 0);
        json children = J(R"json([
            { "type": "numeric_display", "bind": "sp", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
            { "type": "text_display", "bind": "name", "input": true, "x": 10, "y": 60, "w": 120, "h": 36 },
            { "type": "button", "text": "Run", "x": 200, "y": 10, "w": 100, "h": 40, "on_click": { "action": "set", "tag": "run", "value": 1 } },
            { "type": "button", "text": "Jog", "x": 200, "y": 60, "w": 100, "h": 40,
              "on_press": { "action": "inc", "tag": "presses", "by": 1 }, "on_release": { "action": "inc", "tag": "releases", "by": 1 } }
        ])json");
        children.push_back(J(keyboard));
        json scr = { { "name", "s" }, { "scrollable", false }, { "style", { { "bg_color", "#808080" } } }, { "children", children } };
        s = ui().build_screen(scr, "");
        REQUIRE(s);
        REQUIRE(ui().show_screen("s", "none"));
        f_sp = lv_obj_get_child(s, 0);
        f_name = lv_obj_get_child(s, 1);
        b_run = lv_obj_get_child(s, 2);
        b_jog = lv_obj_get_child(s, 3);
        kb = find_class(s, &lv_keyboard_class);
        REQUIRE(kb);
        rt.advance(50);
        lv_obj_update_layout(s);
        REQUIRE(lv_obj_is_hidden(kb));
    }
    void open(lv_obj_t* field)
    {
        finger.tap(field, rt);
        REQUIRE(shown(kb));
        REQUIRE(lv_keyboard_get_textarea(kb) == field);
    }
};

} // namespace

TEST_SUITE("usability") {

TEST_CASE("keyboard: a press beside it closes it and discards what was typed - the value is the one before (#385)")
{
    Machine m;
    SUBCASE("number pad") {
        m.open(m.f_sp);
        lv_textarea_add_text(m.f_sp, "7");
        REQUIRE(ta_text(m.f_sp) == "7");
        m.finger.press(160, 110, m.rt);                         // nothing is there
        CHECK(lv_obj_is_hidden(m.kb));                          // (closed when pressed, not when lifted)
        CHECK(ta_text(m.f_sp) == "42");
        CHECK(m.sp->get_number() == 42);
        CHECK(note().find("Not written") == 0);                 // nobody pressed "Close": it is said that the 7 is gone
        m.finger.release(m.rt);
        CHECK(lv_obj_is_hidden(m.kb));
        CHECK(ta_text(m.f_sp) == "42");
        CHECK(m.sp->get_number() == 42);
        // only "OK" writes: open again, type, confirm
        m.open(m.f_sp);
        lv_textarea_add_text(m.f_sp, "7");
        lv_obj_send_event(m.f_sp, LV_EVENT_READY, nullptr);
        CHECK(m.sp->get_number() == 7);
        CHECK(lv_obj_is_hidden(m.kb));
    }
    SUBCASE("letters") {
        m.open(m.f_name);
        REQUIRE(lv_keyboard_get_mode(m.kb) == LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_textarea_add_text(m.f_name, "x");
        REQUIRE(ta_text(m.f_name) == "x");
        m.finger.tap(160, 110, m.rt);
        CHECK(lv_obj_is_hidden(m.kb));
        CHECK(ta_text(m.f_name) == "hello");
        CHECK(m.name->get().format() == "hello");
    }
    SUBCASE("a press on a key or between the keys is not one beside the keyboard") {
        m.open(m.f_sp);
        lv_area_t k;
        lv_obj_get_coords(m.kb, &k);
        m.finger.tap(k.x1 + 1, k.y1 + 1, m.rt);                 // its edge (the nearest key takes it)
        CHECK(shown(m.kb));
        m.finger.tap(m.f_sp, m.rt);                             // the field that is typed into: stays open
        CHECK(shown(m.kb));
        CHECK(lv_keyboard_get_textarea(m.kb) == m.f_sp);
    }
    SUBCASE("nothing typed: closing says nothing") {
        m.open(m.f_sp);
        m.finger.tap(160, 110, m.rt);
        CHECK(lv_obj_is_hidden(m.kb));
        CHECK(note() == "");
    }
}

TEST_CASE("keyboard: pressing another input field moves the input there instead of closing (#385)")
{
    Machine m;
    m.open(m.f_sp);
    lv_textarea_add_text(m.f_sp, "7");
    m.finger.tap(m.f_name, m.rt);
    CHECK(shown(m.kb));
    CHECK(lv_keyboard_get_textarea(m.kb) == m.f_name);
    CHECK(lv_keyboard_get_mode(m.kb) == LV_KEYBOARD_MODE_TEXT_LOWER);
    CHECK(ta_text(m.f_sp) == "42");                             // what was typed and not confirmed is gone, as before
    CHECK(m.sp->get_number() == 42);
    CHECK(shown(shade_of(m.s)));
    // and back
    m.finger.tap(m.f_sp, m.rt);
    CHECK(shown(m.kb));
    CHECK(lv_keyboard_get_textarea(m.kb) == m.f_sp);
    CHECK(lv_keyboard_get_mode(m.kb) == LV_KEYBOARD_MODE_NUMBER);
    lv_obj_send_event(m.f_sp, LV_EVENT_CANCEL, nullptr);
    CHECK_FALSE(shown(shade_of(m.s)));
}

TEST_CASE("keyboard: what is around it is slightly dark while it is open, the field typed into is not (#385)")
{
    struct Size { int w, h; };
    for(const Size size : { Size{ 320, 240 }, Size{ 480, 320 }, Size{ 800, 480 }, Size{ 1920, 1080 } }) {
        CAPTURE(size.w);
        Display display(size.w, size.h);
        Machine m;
        const int before = Picture().green(160, 110);
        REQUIRE(before == 0x80);
        CHECK(shade_of(m.s) == nullptr);                        // (nothing until a keyboard opens)
        m.open(m.f_sp);
        lv_obj_t* shade = shade_of(m.s);
        REQUIRE(shown(shade));
        lv_area_t a;
        lv_obj_get_coords(shade, &a);
        CHECK(a.x1 == 0);
        CHECK(a.y1 == 0);
        CHECK(a.x2 == size.w - 1);
        CHECK(a.y2 == size.h - 1);
        CHECK(lv_obj_get_index(shade) < lv_obj_get_index(m.kb));          // under the keyboard: its keys are not dimmed
        // a plain blend: no opacity style (LVGL would draw the whole screen into a layer first - slow on a small device)
        CHECK(lv_obj_get_style_opa(shade, LV_PART_MAIN) == LV_OPA_COVER);
        {
            const Picture p;
            const int dark = p.green(160, 110);
            CHECK(dark < before - 30);                          // seen ...
            CHECK(dark > before / 2);                           // ... and what is there can still be read
            lv_area_t f;
            lv_obj_get_coords(m.f_sp, &f);
            CHECK(p.green(f.x1 - 2, f.y1 - 2) == before);       // the field typed into, and a little around it, stays as it is
            lv_obj_get_coords(m.f_name, &f);
            CHECK(p.green(f.x1 - 2, f.y1 - 2) == dark);         // the other field is dimmed with the rest
        }
        m.finger.tap(160, 110, m.rt);
        CHECK_FALSE(shown(shade_of(m.s)));
        CHECK(Picture().green(160, 110) == before);
    }
}

TEST_CASE("keyboard: in a popup a press beside the box closes the keyboard as one in the box does; the popup stays (#385)")
{
    Runtime rt;
    rt.tag("name", std::string("hello"));
    Tag* run = rt.tag("run", TagType::Int, 0);
    REQUIRE(ui().add_screen(J(R"json({ "name": "main", "children": [
        { "type": "button", "text": "Run", "x": 0, "y": 0, "w": 60, "h": 30, "on_click": { "action": "set", "tag": "run", "value": 1 } } ] })json"), ""));
    REQUIRE(ui().add_screen(J(R"json({ "name": "pop", "popup": true, "w": 260, "h": 200, "scrollable": false, "children": [
        { "type": "text_display", "bind": "name", "input": true, "x": 0, "y": 0, "w": 120, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 100 } ] })json"), ""));
    REQUIRE(ui().show_screen("main", "none"));
    REQUIRE(ui().open_popup("pop"));
    rt.advance(50);
    lv_obj_t* back = lv_obj_get_child(lv_layer_top(), -1);
    REQUIRE(back);
    lv_obj_t* box = lv_obj_get_child(back, 0);
    lv_obj_t* field = lv_obj_get_child(box, 0);
    lv_obj_t* kb = find_class(box, &lv_keyboard_class);
    REQUIRE(kb);
    Finger finger;
    for(const bool beside_box : { true, false }) {
        CAPTURE(beside_box);
        finger.tap(field, rt);
        REQUIRE(shown(kb));
        lv_textarea_add_text(field, "x");
        lv_area_t f;
        lv_obj_get_coords(field, &f);
        if(beside_box) finger.tap(10, 10, rt);                  // over "Run" of the screen below
        else finger.tap(f.x2 + 40, f.y1 + 10, rt);              // in the box, right of the field
        CHECK(lv_obj_is_hidden(kb));
        CHECK(ta_text(field) == "hello");
        CHECK(run->get_number() == 0);
        CHECK(ui().open_popups().size() == 1);
    }
    ui().close_popup("");
}

} // TEST_SUITE("usability")

TEST_SUITE("safety") {

TEST_CASE("keyboard: the press that closes it does not reach the button under the finger - no click, no press, no release (#385)")
{
    Machine m;
    SUBCASE("a button with a click (Run)") {
        m.open(m.f_sp);
        m.finger.press(m.b_run, m.rt);
        CHECK(lv_obj_is_hidden(m.kb));
        CHECK_FALSE(lv_obj_has_state(m.b_run, LV_STATE_PRESSED));
        m.finger.release(m.rt);
        CHECK(m.run->get_number() == 0);
        m.finger.tap(m.b_run, m.rt);                            // the keyboard is closed: now it is a press on the button
        CHECK(m.run->get_number() == 1);
    }
    SUBCASE("a button that is ON while held (Jog): neither its press nor its release") {
        m.open(m.f_name);
        m.finger.press(m.b_jog, m.rt);
        CHECK(lv_obj_is_hidden(m.kb));
        CHECK(m.presses->get_number() == 0);
        m.rt.advance(1000);                                     // held: nothing starts later either (long press, repeat)
        CHECK(m.presses->get_number() == 0);
        CHECK_FALSE(lv_obj_has_state(m.b_jog, LV_STATE_PRESSED));
        m.finger.release(m.rt);
        CHECK(m.presses->get_number() == 0);
        CHECK(m.releases->get_number() == 0);                   // (a release without its press would be an OFF nobody asked for)
        m.finger.press(m.b_jog, m.rt);                          // the next press is the button's own, with its release
        CHECK(m.presses->get_number() == 1);
        CHECK(m.releases->get_number() == 0);
        m.finger.release(m.rt);
        CHECK(m.releases->get_number() == 1);
    }
    SUBCASE("the finger slides from beside the keyboard onto the button and lifts there") {
        m.open(m.f_sp);
        m.finger.press(160, 110, m.rt);
        lv_area_t a;
        lv_obj_get_coords(m.b_jog, &a);
        m.finger.point = { (a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2 };
        m.rt.advance(200);
        m.finger.release(m.rt);
        CHECK(m.presses->get_number() == 0);
        CHECK(m.releases->get_number() == 0);
        CHECK(m.run->get_number() == 0);
    }
}

TEST_CASE("keyboard narrower than the screen, opened near the field: a press on a button in sight closes it and does nothing else (#385)")
{
    Machine m(R"json({ "type": "keyboard", "align": "bottom_mid", "w": 150, "h": 100 })json");
    m.open(m.f_sp);
    lv_area_t k, r;
    lv_obj_get_coords(m.kb, &k);
    lv_obj_get_coords(m.b_run, &r);
    REQUIRE((k.x2 < r.x1 || k.x1 > r.x2 || k.y2 < r.y1 || k.y1 > r.y2));      // "Run" is not under the keyboard
    lv_obj_t* shade = shade_of(m.s);
    REQUIRE(shown(shade));
    CHECK(lv_obj_get_index(shade) < lv_obj_get_index(m.kb));
    m.finger.tap(m.b_run, m.rt);
    CHECK(lv_obj_is_hidden(m.kb));
    CHECK(m.run->get_number() == 0);
}

} // TEST_SUITE("safety")

// To look at it (not a check): HML_KEYPAD_SHOTS=<folder> writes pictures of a screen with the number pad and the
// letters open, dark and light, at 480x320, 800x480 and 1920x1080.
TEST_CASE("keyboard: pictures of the dimmed screen for the eye (HML_KEYPAD_SHOTS)")
{
    const char* shots = std::getenv("HML_KEYPAD_SHOTS");
    if(!shots || !*shots) return;
    struct Size { int w, h; };
    for(const Size size : { Size{ 480, 320 }, Size{ 800, 480 }, Size{ 1920, 1080 } })
        for(const bool light : { false, true }) {
            Display display(size.w, size.h);
            Runtime rt;
            set_keyboard_light(light);
            rt.tag("sp", TagType::Float, 42.5);
            rt.tag("name", std::string("Line 1"));
            rt.tag("pv", TagType::Float, 38.2);
            const int w = size.w, h = size.h, u = h / 8;
            const char* bg = light ? "#eef1f5" : "#1c232c";
            const char* fg = light ? "#16202b" : "#f4f6f8";
            auto label = [&](const char* text, int x, int y) {
                return json{ { "type", "label" }, { "text", text }, { "x", x }, { "y", y }, { "style", { { "text_color", fg } } } };
            };
            json children = json::array({
                label("Set value", u / 2, u / 2 + 8),
                json{ { "type", "numeric_display" }, { "bind", "sp" }, { "input", true }, { "decimals", 1 }, { "min", 0 }, { "max", 100 }, { "x", w / 4 }, { "y", u / 2 }, { "w", w / 4 }, { "h", 40 } },
                label("Name", u / 2, u / 2 + 60),
                json{ { "type", "text_display" }, { "bind", "name" }, { "input", true }, { "x", w / 4 }, { "y", u / 2 + 52 }, { "w", w / 4 }, { "h", 40 } },
                json{ { "type", "button" }, { "text", "Run" }, { "x", w - w / 4 - u / 2 }, { "y", u / 2 }, { "w", w / 4 }, { "h", 44 }, { "style", { { "bg_color", "#2e7d32" } } } },
                json{ { "type", "button" }, { "text", "Stop" }, { "x", w - w / 4 - u / 2 }, { "y", u / 2 + 52 }, { "w", w / 4 }, { "h", 44 }, { "style", { { "bg_color", "#c62828" } } } },
                label("Temperature", u / 2, u / 2 + 116),
                json{ { "type", "numeric_display" }, { "bind", "pv" }, { "decimals", 1 }, { "unit", " C" }, { "x", w / 4 }, { "y", u / 2 + 104 }, { "w", w / 4 }, { "h", 40 } },
                json{ { "type", "keyboard" }, { "align", "bottom_mid" }, { "w", "100%" }, { "h", "50%" } },
            });
            json scr = { { "name", "s" }, { "scrollable", false }, { "style", { { "bg_color", bg } } }, { "children", children } };
            lv_obj_t* s = ui().build_screen(scr, "");
            REQUIRE(s);
            REQUIRE(ui().show_screen("s", "none"));
            rt.advance(50);
            Finger finger;
            const std::string base = vformat("%s/%dx%d_%s", shots, size.w, size.h, light ? "light" : "dark");
            save_screenshot(hmltest::Lvgl::get().disp, base + "_0_closed.png");
            finger.tap(lv_obj_get_child(s, 1), rt);
            rt.advance(100);
            save_screenshot(hmltest::Lvgl::get().disp, base + "_1_number.png");
            finger.tap(lv_obj_get_child(s, 3), rt);
            rt.advance(100);
            save_screenshot(hmltest::Lvgl::get().disp, base + "_2_letters.png");
            lv_obj_send_event(lv_obj_get_child(s, 3), LV_EVENT_CANCEL, nullptr);
            set_keyboard_light(false);
        }
}

// A keyboard the screen put inside a panel: the shade went under that whole panel, so the panel's other buttons stayed
// live - one press closed the keyboard AND worked "Stop" (review 5, SAF11). The rule holds wherever the keyboard is.
TEST_CASE("keyboard inside a panel: the press that closes it reaches nothing - not a button of that panel either (review 5, SAF11)" * doctest::test_suite("safety"))
{
    Display display(480, 320);
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Float, 42);
    Tag* run = rt.tag("run", TagType::Int, 0);
    Tag* stop = rt.tag("stop", TagType::Int, 0);
    Tag* jog = rt.tag("jog", TagType::Int, 0);
    lv_obj_t* s = ui().build_screen(J(R"json({ "name": "s", "scrollable": false, "style": { "bg_color": "#808080" }, "children": [
        { "type": "numeric_display", "bind": "sp", "input": true, "x": 10, "y": 10, "w": 120, "h": 36 },
        { "type": "button", "text": "Run", "x": 200, "y": 10, "w": 100, "h": 40, "on_click": { "action": "set", "tag": "run", "value": 1 } },
        { "type": "panel", "x": 0, "y": 120, "w": 480, "h": 200, "scrollable": false, "style": { "bg_color": "#808080", "bg_opa": 255, "border_width": 0, "pad": 0, "radius": 0 }, "children": [
            { "type": "button", "text": "Stop", "x": 380, "y": 0, "w": 80, "h": 30, "on_click": { "action": "set", "tag": "stop", "value": 1 } },
            { "type": "button", "text": "Jog", "x": 380, "y": 40, "w": 80, "h": 30, "on_press": { "action": "inc", "tag": "jog", "by": 1 }, "on_release": { "action": "inc", "tag": "jog", "by": 1 } },
            { "type": "keyboard", "x": 0, "y": 40, "w": 360, "h": 130 } ] }
    ] })json"), "");
    REQUIRE(s);
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    Finger f;
    lv_obj_t* field = lv_obj_get_child(s, 0);
    lv_obj_t* b_run = lv_obj_get_child(s, 1);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    lv_obj_t* panel = lv_obj_get_parent(kb);
    REQUIRE(panel != s);
    lv_obj_t* b_stop = lv_obj_get_child(panel, 0);
    lv_obj_t* b_jog = lv_obj_get_child(panel, 1);
    lv_area_t stop_at;
    lv_obj_get_coords(b_stop, &stop_at);
    const int before = Picture().green(stop_at.x1 - 6, stop_at.y1 + 4);       // the panel, beside "Stop"
    REQUIRE(before == 0x80);

    SUBCASE("a button of the keyboard's own panel") {
        f.tap(field, rt);
        REQUIRE(shown(kb));
        f.tap(b_stop, rt);
        CHECK(stop->get_number() == 0);                         // the press closed the keyboard, and nothing else
        CHECK_FALSE(shown(kb));
        f.tap(b_stop, rt);                                      // the keyboard is closed: now it is a press on the button
        CHECK(stop->get_number() == 1);
    }
    SUBCASE("a button of that panel that acts on press and on release") {
        f.tap(field, rt);
        REQUIRE(shown(kb));
        f.tap(b_jog, rt);
        CHECK(jog->get_number() == 0);
        CHECK_FALSE(shown(kb));
    }
    SUBCASE("a button outside the panel, as ever") {
        f.tap(field, rt);
        REQUIRE(shown(kb));
        f.tap(b_run, rt);
        CHECK(run->get_number() == 0);
        CHECK_FALSE(shown(kb));
    }
    SUBCASE("the keys are pressed through the shade and are not dimmed; the panel around them is") {
        f.tap(field, rt);
        REQUIRE(shown(kb));
        lv_obj_t* shade = shade_of(s);
        REQUIRE(shown(shade));
        CHECK(lv_obj_get_index(shade) > lv_obj_get_index(panel));                 // over the panel the keyboard is in
        lv_area_t k;
        lv_obj_get_coords(kb, &k);
        const int key_closed_look = Picture().green(k.x1 + 1, k.y1 + 1);
        {
            const Picture p;
            CHECK(p.green(stop_at.x1 - 6, stop_at.y1 + 4) < before - 30);         // the panel beside "Stop": dimmed
            CHECK(p.green(k.x2 + 8, k.y1 + 4) < before - 30);                     // ... and right beside the keyboard
        }
        // a press on the keyboard is the keyboard's: it stays open, and no button is worked
        const std::string was = lv_textarea_get_text(field);
        f.tap((k.x1 + k.x2) / 2, (k.y1 + k.y2) / 2, rt);
        CHECK(shown(kb));
        CHECK(stop->get_number() == 0);
        CHECK(run->get_number() == 0);
        // ... and it is not drawn dark: the same picture of it as without the shade (the shade put away by hand)
        lv_obj_set_hidden(shade, true);
        rt.advance(30);
        const int plain = Picture().green(k.x1 + 1, k.y1 + 1);
        CHECK(key_closed_look == plain);
        lv_obj_set_hidden(shade, false);
        lv_obj_send_event(field, LV_EVENT_CANCEL, nullptr);
        (void)was;
    }
    CHECK(sp->get_number() == 42);
}

namespace {
lv_obj_t* note_obj()
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
        lv_obj_t* c = lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(i));
        if(lv_obj_check_type(c, &lv_label_class) && !lv_obj_is_hidden(c)) return c;
    }
    return nullptr;
}
bool overlap(lv_obj_t* a, lv_obj_t* b)
{
    lv_area_t x, y;
    lv_obj_get_coords(a, &x);
    lv_obj_get_coords(b, &y);
    return x.x1 <= y.x2 && y.x1 <= x.x2 && x.y1 <= y.y2 && y.y1 <= x.y2;
}
} // namespace

TEST_CASE("keypad: the note of the range is not under the keypad - a field low on the screen has the pad above it, the note goes below")
{
    Display d(480, 320);
    Runtime rt;
    rt.tag("flow", TagType::Int, 80, 20, 120);
    Finger finger;
    // (as the flow input of showcase35: low on the screen, so the pad opens above it)
    json scr = { { "name", "s" }, { "scrollable", false }, { "children", J(R"json([
        { "type": "numeric_display", "bind": "flow", "input": true, "x": 8, "y": 154, "w": 144, "h": 48 },
        { "type": "numeric_display", "bind": "flow", "input": true, "x": 8, "y": 60, "w": 144, "h": 48 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s);
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    lv_obj_t* kb = find_class(s, &lv_keyboard_class);
    REQUIRE(kb);
    for(int i = 0; i < 2; i++) {
        CAPTURE(i);
        lv_obj_t* f = lv_obj_get_child(s, i);
        finger.tap(f, rt);
        REQUIRE(shown(kb));
        lv_obj_update_layout(lv_layer_top());
        lv_obj_t* n = note_obj();
        REQUIRE(n);
        CHECK(std::string(lv_label_get_text(n)).find("20 - 120") != std::string::npos);
        CHECK_FALSE(overlap(n, kb));
        CHECK_FALSE(overlap(n, f));
        lv_area_t na, fa;
        lv_obj_get_coords(n, &na);
        lv_obj_get_coords(f, &fa);
        if(i == 1) CHECK(na.y2 < fa.y1);                        // (room above, the pad below: the note stays above, as before)
        lv_obj_send_event(f, LV_EVENT_CANCEL, nullptr);
        rt.advance(50);
    }
    ui().unload_all();
}
