#pragma once
// Frame pacing: drawing never takes the whole main loop. Every pass of the main loop that draws a frame is a pass in
// which no touch, tag change or script is handled; a screen that is heavy to draw for the device (a big screen, many
// things moving) would otherwise draw frame after frame and leave nothing for the rest.
//
// The time of each frame is measured (a moving average); the period of LVGL's refresh is set so that drawing takes at
// most display.draw_share percent of the time (default 50): a frame of 57 ms -> one every 114 ms (8.8 frames/s). The
// fastest is display.max_fps (default 60). Light screens are not touched: their frames are far below the share.
// When frames stay limited for 5 s and 25 frames in a row the system log says so, with the time of a frame (and again when they
// are not). The first frames (the whole screen, fonts and images loaded) are not measured.
#include <cstdint>
#include "lvgl.h"

namespace hml {

class FramePacer {
public:
    // max_fps 1..120, draw_share 10..100 (percent of the time; 100 = no limit)
    void configure(int max_fps, int draw_share);
    void attach(lv_display_t* disp);          // listens to the display's refreshes and sets its refresh period
    void detach();

    // one frame drew for `ms` (wall time): the refresh period that follows from it (the events call it; tests too,
    // with now_ms: the time in ms - 0 = the real one)
    uint32_t note_frame(double ms, uint32_t now_ms = 0);
    static constexpr int kStartFrames = 3;    // not measured
    static constexpr int kWarnFrames = 25;    // limited frames before the warning (and 5 s)
    uint32_t period() const { return period_; }
    uint32_t base_period() const { return base_; }
    bool limited() const { return limited_; }
    bool warned() const { return warned_; }

private:
    static void on_event(lv_event_t* e);
    lv_display_t* disp_ = nullptr;
    uint32_t base_ = 16, period_ = 16;
    int share_ = 50;
    double avg_ms_ = 0;
    bool limited_ = false;
    bool warned_ = false;
    uint32_t limited_since_ = 0;              // (a slow first frame at the start is not worth a warning)
    int frames_ = 0, limited_frames_ = 0;     // measured so far (up to kStartFrames); limited ones in a row
    uint32_t last_frame_ms_ = 0;
};

FramePacer& frame_pacer();

}  // namespace hml
