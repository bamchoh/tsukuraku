// What the drawing of a display costs, for --stats (render_stats.hpp).
#include "render_stats.hpp"
#include <chrono>
#include <cstdio>
#include "src/display/lv_display_private.h"     // (inv_areas: what a refresh is about to draw)

namespace hml {
namespace {

using clock = std::chrono::steady_clock;
RenderStats s_stats;
clock::time_point s_refr_start, s_render_start, s_flush_start;
double s_flush_in_frame = 0;
bool s_in_frame = false, s_rendering = false;

double us(clock::time_point from) { return std::chrono::duration<double, std::micro>(clock::now() - from).count(); }

void on_event(lv_event_t* e)
{
    lv_display_t* d = static_cast<lv_display_t*>(lv_event_get_target(e));
    switch(lv_event_get_code(e)) {
    case LV_EVENT_REFR_START:
        s_refr_start = clock::now();
        s_in_frame = true;
        s_rendering = false;
        s_flush_in_frame = 0;
        break;
    case LV_EVENT_RENDER_START: {
        if(!s_in_frame) break;
        s_render_start = clock::now();
        s_rendering = true;
        s_stats.layout_us += std::chrono::duration<double, std::micro>(s_render_start - s_refr_start).count();
        // the areas of this refresh, after LVGL joined them
        for(uint32_t i = 0; i < d->inv_p; i++) {
            if(d->inv_area_joined[i]) continue;
            const lv_area_t& a = d->inv_areas[i];
            const double px = static_cast<double>(lv_area_get_size(&a));
            s_stats.area_px += px;
            if(px > static_cast<double>(lv_area_get_size(&s_stats.biggest)) || s_stats.biggest.x2 < s_stats.biggest.x1)
                s_stats.biggest = a;
        }
        break;
    }
    case LV_EVENT_FLUSH_START:
        s_flush_start = clock::now();
        break;
    case LV_EVENT_FLUSH_FINISH:
        s_flush_in_frame += us(s_flush_start);
        break;
    case LV_EVENT_REFR_READY: {
        if(!s_in_frame) break;
        s_in_frame = false;
        if(!s_rendering) break;                     // (nothing was invalid: no frame)
        const double frame = us(s_refr_start);
        const double render = us(s_render_start);
        s_stats.frames++;
        s_stats.flush_us += s_flush_in_frame;
        s_stats.render_us += render > s_flush_in_frame ? render - s_flush_in_frame : 0;
        if(frame > s_stats.max_frame_us) s_stats.max_frame_us = frame;
        break;
    }
    default:
        break;
    }
}

}  // namespace

void render_stats_attach(lv_display_t* disp)
{
    for(lv_event_code_t c : { LV_EVENT_REFR_START, LV_EVENT_RENDER_START, LV_EVENT_FLUSH_START, LV_EVENT_FLUSH_FINISH,
                              LV_EVENT_REFR_READY })
        lv_display_add_event_cb(disp, on_event, c, nullptr);
}

void render_stats_detach(lv_display_t* disp)
{
    while(lv_display_remove_event_cb_with_user_data(disp, on_event, nullptr) > 0) {}
    s_in_frame = false;
}

RenderStats render_stats_take()
{
    RenderStats s = s_stats;
    s_stats = RenderStats{};
    return s;
}

std::string render_stats_line(const RenderStats& s, double seconds, lv_display_t* disp)
{
    char buf[320];
    if(s.frames == 0) {
        std::snprintf(buf, sizeof buf, "draw: nothing was drawn");
        return buf;
    }
    const double screen = static_cast<double>(lv_display_get_horizontal_resolution(disp)) * lv_display_get_vertical_resolution(disp);
    const double n = s.frames;
    std::snprintf(buf, sizeof buf,
                  "draw: %.0f frames/s, area avg %.0f%% of the screen, biggest %dx%d at %d,%d; "
                  "per frame: layout %.2f, render %.2f, flush %.2f ms (longest frame %.1f ms)",
                  n / seconds, screen > 0 ? s.area_px / n / screen * 100 : 0,
                  static_cast<int>(lv_area_get_width(&s.biggest)), static_cast<int>(lv_area_get_height(&s.biggest)),
                  static_cast<int>(s.biggest.x1), static_cast<int>(s.biggest.y1),
                  s.layout_us / n / 1000, s.render_us / n / 1000, s.flush_us / n / 1000, s.max_frame_us / 1000);
    return buf;
}

}  // namespace hml
