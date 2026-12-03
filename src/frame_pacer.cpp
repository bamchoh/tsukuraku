// Frame pacing: drawing never takes the whole main loop (frame_pacer.hpp).
#include "frame_pacer.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include "util.hpp"

namespace hml {
namespace {
using clock = std::chrono::steady_clock;
clock::time_point s_start;
bool s_in_frame = false, s_drew = false;
}  // namespace

void FramePacer::configure(int max_fps, int draw_share)
{
    max_fps = std::clamp(max_fps, 1, 120);
    share_ = std::clamp(draw_share, 10, 100);
    base_ = static_cast<uint32_t>(std::lround(1000.0 / max_fps));
    if(base_ < 1) base_ = 1;
    avg_ms_ = 0;
    limited_ = warned_ = false;
    frames_ = limited_frames_ = 0;
    last_frame_ms_ = 0;
    period_ = base_;
    if(disp_) lv_timer_set_period(lv_display_get_refr_timer(disp_), period_);
}

void FramePacer::attach(lv_display_t* disp)
{
    detach();
    disp_ = disp;
    if(!disp_) return;
    for(lv_event_code_t c : { LV_EVENT_REFR_START, LV_EVENT_RENDER_START, LV_EVENT_REFR_READY })
        lv_display_add_event_cb(disp_, on_event, c, this);
    lv_timer_set_period(lv_display_get_refr_timer(disp_), period_);
}

void FramePacer::detach()
{
    if(disp_) lv_display_remove_event_cb_with_user_data(disp_, on_event, this);
    disp_ = nullptr;
    s_in_frame = false;
}

uint32_t FramePacer::note_frame(double ms, uint32_t now_ms)
{
    // the first frames draw the whole screen and load fonts and images: not what a frame costs (review 3 PCP2: a
    // "a frame takes 25 ms" warning at every start, on a screen that did not move)
    if(frames_ < kStartFrames) { frames_++; return period_; }
    avg_ms_ = avg_ms_ <= 0 ? ms : avg_ms_ * 0.7 + ms * 0.3;
    uint32_t p = base_;
    if(share_ < 100) p = std::max(base_, static_cast<uint32_t>(std::ceil(avg_ms_ * 100.0 / share_)));
    p = std::min<uint32_t>(p, 1000);
    if(p != period_) {
        period_ = p;
        if(disp_) lv_timer_set_period(lv_display_get_refr_timer(disp_), period_);
    }
    // limited: clearly slower than max_fps (a little hysteresis, so that it does not say so at every frame)
    const bool now_limited = limited_ ? period_ > base_ + base_ / 4 : period_ > base_ + base_ / 2;
    const uint32_t t = now_ms ? now_ms : millis();
    if(now_limited && !limited_) { limited_since_ = t; limited_frames_ = 0; }
    limited_ = now_limited;
    // frames one after the other, held back by the period: a screen that would draw more if it could. A slow frame
    // now and then on a still screen (far apart) is no slow screen.
    if(limited_) limited_frames_ = t - last_frame_ms_ <= 2 * period_ + 50 ? limited_frames_ + 1 : 0;
    last_frame_ms_ = t;
    // said when it lasts: 5 s and many frames in a row
    if(limited_ && !warned_ && t - limited_since_ >= 5000 && limited_frames_ >= kWarnFrames) {
        warned_ = true;
        HML_WARN("display: a frame takes %.0f ms to draw - frames limited to %.1f/s so that touch, tags and "
                 "scripts keep %d%% of the time (display.draw_share). A smaller screen or fewer moving things "
                 "draw faster.", avg_ms_, 1000.0 / period_, 100 - share_);
    }
    else if(!limited_ && warned_) {
        warned_ = false;
        HML_INFO("display: frames are drawn at full speed again (%.0f ms a frame)", avg_ms_);
    }
    return period_;
}

void FramePacer::on_event(lv_event_t* e)
{
    FramePacer* self = static_cast<FramePacer*>(lv_event_get_user_data(e));
    switch(lv_event_get_code(e)) {
    case LV_EVENT_REFR_START:
        s_start = clock::now();
        s_in_frame = true;
        s_drew = false;
        break;
    case LV_EVENT_RENDER_START:
        s_drew = true;
        break;
    case LV_EVENT_REFR_READY:
        if(s_in_frame && s_drew)
            self->note_frame(std::chrono::duration<double, std::milli>(clock::now() - s_start).count());
        s_in_frame = false;
        break;
    default:
        break;
    }
}

FramePacer& frame_pacer()
{
    static FramePacer instance;
    return instance;
}

}  // namespace hml
