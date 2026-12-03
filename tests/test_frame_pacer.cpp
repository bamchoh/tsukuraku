// Frame pacing: drawing never takes the whole main loop (src/frame_pacer.hpp).
#include <doctest.h>
#include "frame_pacer.hpp"
#include "lvgl_fixture.hpp"
#include "src/misc/lv_timer_private.h"      // (the period of the refresh timer)

using namespace hml;

TEST_SUITE("performance efficiency") {
TEST_CASE("frame pacer: light frames run at max_fps; a heavy frame spreads the frames to the share; back again")
{
    FramePacer p;
    p.configure(60, 50);
    CHECK(p.base_period() == 17);
    for(int i = 0; i < 5; i++) p.note_frame(2);
    CHECK(p.period() == 17);
    CHECK_FALSE(p.limited());
    for(int i = 0; i < 30; i++) p.note_frame(57);              // the 1080p demo on a small CPU
    CHECK(p.period() >= 112);
    CHECK(p.period() <= 116);                                  // drawing takes half the time
    CHECK(p.limited());
    for(int i = 0; i < 30; i++) p.note_frame(3);
    CHECK(p.period() == 17);
    CHECK_FALSE(p.limited());
}

TEST_CASE("frame pacer: draw_share 100 never limits; max_fps sets the fastest; a frame of seconds stops at 1 s")
{
    FramePacer p;
    p.configure(60, 100);
    for(int i = 0; i < 10; i++) p.note_frame(57);
    CHECK(p.period() == 17);
    p.configure(10, 50);
    CHECK(p.base_period() == 100);
    for(int i = 0; i < 10; i++) p.note_frame(20);
    CHECK(p.period() == 100);                                  // 20 ms a frame: well within 10 frames/s
    for(int i = 0; i < 30; i++) p.note_frame(5000);
    CHECK(p.period() == 1000);
    p.configure(500, 1);                                       // out of range: clamped
    CHECK(p.base_period() == 8);
}

TEST_CASE("frame pacer: a slow start and a still screen are no warning; a screen that stays slow is")
{
    // (review 3 PCP2: "a frame takes 25 ms" at every start, on a screen that did not move)
    FramePacer p;
    p.configure(60, 50);
    uint32_t t = 1000;
    for(int i = 0; i < FramePacer::kStartFrames; i++) p.note_frame(300, t += 20);   // the first frames: not measured
    CHECK(p.period() == 17);
    CHECK_FALSE(p.limited());
    // then a few slow frames far apart (a value changes now and then): limited, but no warning however long it lasts
    for(int i = 0; i < 40; i++) p.note_frame(30, t += 1000);
    CHECK(p.limited());
    CHECK_FALSE(p.warned());
    // frames that keep coming slow for more than 5 s: said
    for(int i = 0; i < FramePacer::kWarnFrames; i++) p.note_frame(30, t += p.period());
    CHECK(p.warned());
    for(int i = 0; i < 30; i++) p.note_frame(2, t += 17);
    CHECK_FALSE(p.warned());
}

TEST_CASE("frame pacer: attached, it sets the display's refresh period from the frames it sees")
{
    hmltest::Runtime rt;
    lv_display_t* disp = hmltest::Lvgl::get().disp;
    FramePacer p;
    p.configure(30, 50);
    p.attach(disp);
    CHECK(lv_display_get_refr_timer(disp)->period == 33);
    lv_obj_t* box = lv_obj_create(lv_screen_active());
    lv_obj_set_size(box, 50, 50);
    hmltest::Lvgl::get().render();                             // a frame: measured (fast here: the period stays)
    CHECK(p.period() == 33);
    p.detach();
    p.configure(60, 50);                                       // detached: the display is not touched
    CHECK(lv_display_get_refr_timer(disp)->period == 33);
    lv_timer_set_period(lv_display_get_refr_timer(disp), LV_DEF_REFR_PERIOD);
    lv_obj_delete(box);
}
}
