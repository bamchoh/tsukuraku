// "overflow": N of a panel (#487): its children are drawn and pressed up to N px outside it, not beyond; it does not scroll.
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "ui.hpp"
#include "src/core/lv_obj_draw_private.h"     // (lv_obj_get_ext_draw_size)

using namespace hml;
using hmltest::Runtime;

namespace {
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
};
} // namespace

TEST_CASE("panel overflow: the children are drawn and pressed up to N px outside the panel, not beyond; the panel does not scroll")
{
    Runtime rt;
    Tag* a = rt.tag("a", TagType::Int, 0);
    Tag* b = rt.tag("b", TagType::Int, 0);
    Tag* c = rt.tag("c", TagType::Int, 0);
    // panel 1 (overflow 40): x 20 .. 140, y 20 .. 80 - shown up to x 180. Button A at x 120 .. 170 (half outside), B at
    // 190 .. 230 (beyond N). Panel 2 (no overflow): button C as A, half outside.
    json scr = json::parse(R"json({ "name": "s", "scrollable": false, "style": { "pad": 0 }, "children": [
        { "type": "panel", "x": 20, "y": 20, "w": 120, "h": 60, "overflow": 40, "scrollable": true, "style": { "pad": 0, "border_width": 0 }, "children": [
          { "type": "button", "x": 100, "y": 10, "w": 50, "h": 40, "on_click": { "action": "inc", "tag": "a", "by": 1 } },
          { "type": "button", "x": 170, "y": 10, "w": 40, "h": 40, "on_click": { "action": "inc", "tag": "b", "by": 1 } } ] },
        { "type": "panel", "x": 20, "y": 120, "w": 120, "h": 60, "style": { "pad": 0, "border_width": 0 }, "children": [
          { "type": "button", "x": 100, "y": 10, "w": 50, "h": 40, "on_click": { "action": "inc", "tag": "c", "by": 1 } } ] } ] })json");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("s", "none"));
    Finger f;
    rt.advance(50);

    lv_obj_t* p1 = lv_obj_get_child(lv_screen_active(), 0);
    lv_obj_t* p2 = lv_obj_get_child(lv_screen_active(), 1);
    REQUIRE(p1);
    REQUIRE(p2);
    CHECK(lv_obj_is_overflow_visible(p1));
    CHECK(lv_obj_get_ext_draw_size(p1) == 40);
    CHECK_FALSE(lv_obj_is_scrollable(p1));        // ("scrollable": true does not turn it on again)
    CHECK_FALSE(lv_obj_is_overflow_visible(p2));
    CHECK(lv_obj_is_scrollable(p2));

    auto tap = [&](int32_t x, int32_t y) {
        f.point = { x, y }; f.pressed = true; rt.advance(60);
        f.pressed = false; rt.advance(100);
    };
    tap(165, 45);                    // A, outside the panel, within 40 px
    CHECK(a->get_number() == 1);
    tap(130, 45);                    // A, inside the panel
    CHECK(a->get_number() == 2);
    tap(210, 45);                    // B: beyond 40 px - not pressed
    CHECK(b->get_number() == 0);
    tap(165, 145);                   // C, outside a panel without overflow - not pressed
    CHECK(c->get_number() == 0);
    tap(130, 145);                   // ... inside it, it is
    CHECK(c->get_number() == 1);
}

TEST_CASE("panel overflow: 0 is off; a value outside 1 .. 1024 takes the nearest")
{
    Runtime rt;
    json scr = json::parse(R"json({ "name": "s", "children": [
        { "type": "panel", "overflow": 0 }, { "type": "panel", "overflow": 5000 }, { "type": "panel", "overflow": -3 }, { "type": "panel", "overflow": 12.7 } ] })json");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(20);
    lv_obj_t* s = lv_screen_active();
    CHECK_FALSE(lv_obj_is_overflow_visible(lv_obj_get_child(s, 0)));
    CHECK(lv_obj_is_scrollable(lv_obj_get_child(s, 0)));
    CHECK(lv_obj_get_ext_draw_size(lv_obj_get_child(s, 1)) == 1024);
    CHECK(lv_obj_get_ext_draw_size(lv_obj_get_child(s, 2)) >= 1);
    CHECK(lv_obj_is_overflow_visible(lv_obj_get_child(s, 2)));
    CHECK(lv_obj_get_ext_draw_size(lv_obj_get_child(s, 3)) == 12);
}
