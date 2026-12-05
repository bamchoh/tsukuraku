// The three changes made to LVGL when it is downloaded (cmake/lvgl_*.cmake, issue 424) keep what LVGL did:
//   - lvgl_label_refr.cmake: the labels that wait for a layout are in a list of the display, not one display event each;
//   - lvgl_layout_walk.cmake: a layout update goes only where something is marked, not through every widget.
// (What they are for - the time of a large screen - is in test_screen_build.cpp, with the medium tests.)
#include <doctest.h>
#include <string>
#include <vector>
#include "lvgl_fixture.hpp"
#include "src/misc/lv_text_private.h"
#include "util.hpp"

using hmltest::Runtime;

TEST_SUITE("functional suitability") {

// The layout update goes only where something is marked (cmake/lvgl_layout_walk.cmake): what is marked is still found
// - deep in the tree, under a parent it was moved to, after the widget before it was laid out.
TEST_CASE("layout update: a widget marked deep in the tree, one moved to another parent and one that only has to readjust its scrolling are reached")
{
    Runtime rt;
    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_t* a = lv_obj_create(scr);
    lv_obj_t* b = lv_obj_create(scr);
    lv_obj_set_size(a, 200, 100);
    lv_obj_set_size(b, 200, 100);
    lv_obj_set_pos(b, 0, 110);
    lv_obj_t* deep = a;
    for(int i = 0; i < 6; i++) { deep = lv_obj_create(deep); lv_obj_set_size(deep, lv_pct(100), lv_pct(100)); lv_obj_set_style_pad_all(deep, 0, 0); lv_obj_set_style_border_width(deep, 0, 0); }
    lv_obj_t* leaf = lv_label_create(deep);
    lv_label_set_text(leaf, "x");
    lv_obj_update_layout(scr);
    const int32_t w0 = lv_obj_get_width(leaf);
    REQUIRE(w0 > 0);
    // a change deep in a tree that is laid out already
    lv_label_set_text(leaf, "a much longer text");
    lv_obj_update_layout(scr);
    CHECK(lv_obj_get_width(leaf) > w0);
    // changed, then moved under a parent whose tree is clean: found there
    lv_obj_set_width(leaf, 33);
    lv_obj_set_parent(leaf, b);
    lv_obj_update_layout(scr);
    CHECK(lv_obj_get_width(leaf) == 33);
    CHECK(lv_obj_get_x(leaf) == 0);
    // a whole branch that is marked moves to the other parent
    lv_obj_t* branch = lv_obj_get_child(a, 0);
    lv_obj_t* in_branch = lv_obj_create(deep);
    lv_obj_set_size(in_branch, 17, 19);
    lv_obj_set_parent(branch, b);
    lv_obj_update_layout(scr);
    CHECK(lv_obj_get_width(in_branch) == 17);
    CHECK(lv_obj_get_height(in_branch) == 19);
    // a parent scrolled to its end loses the child that made it that long: it is scrolled back at the next layout
    lv_obj_t* tall = lv_obj_create(a);
    lv_obj_set_size(tall, 50, 400);
    lv_obj_update_layout(scr);
    lv_obj_scroll_to_y(a, 1000, LV_ANIM_OFF);
    CHECK(lv_obj_get_scroll_y(a) > 0);
    lv_obj_delete(tall);
    lv_obj_update_layout(scr);
    CHECK(lv_obj_get_scroll_y(a) == 0);
    // the size of a parent in percent follows through two levels
    lv_obj_set_size(a, 120, 80);
    lv_obj_t* pct = lv_obj_create(a);
    lv_obj_set_style_pad_all(a, 0, 0);
    lv_obj_set_style_border_width(a, 0, 0);
    lv_obj_set_size(pct, lv_pct(50), lv_pct(50));
    lv_obj_update_layout(scr);
    CHECK(lv_obj_get_width(pct) == 60);
    lv_obj_set_size(a, 240, 80);
    lv_obj_update_layout(scr);
    CHECK(lv_obj_get_width(pct) == 120);
    lv_obj_delete(scr);
}

// The labels that wait for a layout are in a list of the display (cmake/lvgl_label_refr.cmake): the display has no
// event callback for each of them, a label that is deleted while it waits leaves the list, and all get their text.
TEST_CASE("labels that wait for the layout: one callback of the display for all of them, none for a deleted one")
{
    Runtime rt;
    lv_display_t* disp = hmltest::Lvgl::get().disp;
    lv_obj_t* scr = lv_obj_create(nullptr);
    const uint32_t before = lv_display_get_event_count(disp);
    std::vector<lv_obj_t*> labels;
    for(int i = 0; i < 300; i++) {
        lv_obj_t* l = lv_label_create(scr);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(l, 30, 16);
        lv_label_set_text(l, "a long text that does not fit");
        labels.push_back(l);
    }
    CHECK(lv_display_get_event_count(disp) <= before + 2);    // (it was + 300)
    // some are deleted while they wait - the first ones, the last ones, some in the middle
    for(int i : { 0, 1, 299, 298, 150, 151, 2 }) { lv_obj_delete(labels[static_cast<size_t>(i)]); labels[static_cast<size_t>(i)] = nullptr; }
    lv_obj_update_layout(scr);
    for(lv_obj_t* l : labels) {
        if(!l) continue;
        const std::string shown = lv_label_get_text(l);
        CHECK(shown.find("...") != std::string::npos);          // (measured after the layout: cut to the 30 px)
        if(shown.find("...") == std::string::npos) break;
    }
    // a text set later is measured at the next layout, as ever
    lv_label_set_text(labels[10], "another long text for it");
    CHECK(std::string(lv_label_get_text(labels[10])) == "another long text for it");
    lv_obj_update_layout(scr);
    CHECK(std::string(lv_label_get_text(labels[10])).find("...") != std::string::npos);
    CHECK(lv_display_get_event_count(disp) <= before + 2);
    // a whole screen of waiting labels is deleted: nothing of them is left to be refreshed
    for(lv_obj_t* l : labels) if(l) lv_label_set_text(l, "changed again, and then the screen goes");
    lv_obj_delete(scr);
    lv_obj_t* other = lv_obj_create(nullptr);
    lv_obj_update_layout(other);                              // (would touch the deleted labels)
    lv_obj_delete(other);
}

// (review 5 SEC2: LVGL remembers the input device it read last and gave it out after it was deleted - the runtime
// asks "which pointer is this press of" in many places, and wrote into freed memory; AddressSanitizer stopped the
// tests at the first one. cmake/lvgl_indev_delete.cmake)
TEST_CASE("an input device that is deleted is not the active one any more")
{
    Runtime rt;
    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, [](lv_indev_t*, lv_indev_data_t* d) { d->state = LV_INDEV_STATE_RELEASED; });
    lv_indev_set_display(indev, hmltest::Lvgl::get().disp);
    // (a read that ends early - the device is switched off, a screen is fading in - leaves it "the active one")
    lv_indev_enable(indev, false);
    lv_indev_read(indev);
    REQUIRE(lv_indev_active() == indev);
    lv_indev_delete(indev);
    CHECK(lv_indev_active() == nullptr);
    // ... and a device that is not the active one leaves the active one alone
    lv_indev_t* a = lv_indev_create();
    lv_indev_t* b = lv_indev_create();
    for(lv_indev_t* i : { a, b }) {
        lv_indev_set_type(i, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(i, [](lv_indev_t*, lv_indev_data_t* d) { d->state = LV_INDEV_STATE_RELEASED; });
        lv_indev_set_display(i, hmltest::Lvgl::get().disp);
        lv_indev_enable(i, false);
    }
    lv_indev_read(a);
    lv_indev_delete(b);
    CHECK(lv_indev_active() == a);
    lv_indev_delete(a);
    CHECK(lv_indev_active() == nullptr);
}

TEST_CASE("a long text without a space: a label lays it out in a time that grows with its length, not with the square (review 5 FR9)")
{
    hmltest::Lvgl::get();
    // (cmake/lvgl_long_word.cmake: lv_text_get_next_word walked the rest of the word for every line - 100 000
    // characters took 6 s, 300 000 a minute; the same text with spaces 70 ms)
    const std::string text(200000, 'A');
    lv_obj_t* label = lv_label_create(lv_screen_active());
    lv_obj_set_width(label, 800);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    const uint32_t t0 = hml::millis();
    lv_label_set_text(label, text.c_str());
    lv_obj_update_layout(label);
    const uint32_t took = hml::millis() - t0;
    CHECK(took < 1500);
    // the lines are what they were: as many letters as fit, every letter in one of them
    const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    uint32_t pos = 0, lines = 0, first = 0;
    while(pos < 5000) {
        lv_text_attributes_t a;
        lv_text_attributes_init(&a);
        a.max_width = 800;
        const uint32_t n = lv_text_get_next_line(text.c_str() + pos, 5000 - pos, font, nullptr, &a);
        REQUIRE(n > 0);
        if(lines++ == 0) first = n;
        else if(pos + n < 5000) CHECK(n == first);
        pos += n;
    }
    CHECK(first > 20);
    CHECK(lv_obj_get_height(label) >= static_cast<int32_t>(200000 / first) * lv_font_get_line_height(font));
    // a word that fits is not broken, one that does not goes to the next line whole (the walk ends early only for one that does not fit)
    const std::string words = "aaa " + std::string(40, 'b') + " ccc";
    lv_text_attributes_t a;
    lv_text_attributes_init(&a);
    a.max_width = 30 * lv_font_get_glyph_width(font, 'b', 'b');     // "aaa " and most of the b's
    CHECK(lv_text_get_next_line(words.c_str(), static_cast<uint32_t>(words.size()), font, nullptr, &a) == 4);
    lv_obj_delete(label);
}

}
