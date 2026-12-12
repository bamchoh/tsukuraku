// What the keypad tests share: a scripted finger, the display in another size, and how to find what is on the screen.
#pragma once
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "ui.hpp"

#include <string>

namespace kptest {

inline hml::json J(const char* text) { return hml::json::parse(text); }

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
    Finger(const Finger&) = delete;
    Finger& operator=(const Finger&) = delete;
    void press(int32_t x, int32_t y, hmltest::Runtime& rt) { point = { x, y }; pressed = true; rt.advance(60, 10); }
    void press(lv_obj_t* obj, hmltest::Runtime& rt)
    {
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        press((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, rt);
    }
    void release(hmltest::Runtime& rt) { pressed = false; rt.advance(60, 10); }
    void tap(lv_obj_t* obj, hmltest::Runtime& rt) { press(obj, rt); release(rt); }
    void tap(int32_t x, int32_t y, hmltest::Runtime& rt) { press(x, y, rt); release(rt); }
};

// The display of the tests in another size, for as long as this lives.
struct Display {
    Display(int32_t w, int32_t h) { lv_display_set_resolution(hmltest::Lvgl::get().disp, w, h); }
    ~Display() { lv_display_set_resolution(hmltest::Lvgl::get().disp, 320, 240); }
    Display(const Display&) = delete;
    Display& operator=(const Display&) = delete;
};

inline std::string ta_text(lv_obj_t* ta) { return lv_textarea_get_text(ta); }
inline bool shown(lv_obj_t* o) { return o && !lv_obj_is_hidden(o); }

// The note beside a field (a label on the top layer), nullptr / "" when there is none.
inline lv_obj_t* note_obj()
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
        lv_obj_t* c = lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(i));
        if(lv_obj_check_type(c, &lv_label_class) && !lv_obj_is_hidden(c)) return c;
    }
    return nullptr;
}
inline std::string note()
{
    lv_obj_t* n = note_obj();
    return n ? lv_label_get_text(n) : "";
}

inline lv_obj_t* find_class(lv_obj_t* parent, const lv_obj_class_t* cls)
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t* c = lv_obj_get_child(parent, static_cast<int32_t>(i));
        if(lv_obj_check_type(c, cls)) return c;
        if(lv_obj_t* f = find_class(c, cls)) return f;
    }
    return nullptr;
}

inline lv_area_t coords(lv_obj_t* o)
{
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    return a;
}
inline bool overlap(const lv_area_t& x, const lv_area_t& y) { return x.x1 <= y.x2 && y.x1 <= x.x2 && x.y1 <= y.y2 && y.y1 <= x.y2; }
inline bool overlap(lv_obj_t* a, lv_obj_t* b) { return overlap(coords(a), coords(b)); }

} // namespace kptest
