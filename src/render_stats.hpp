#pragma once
// What the drawing of a display costs, for --stats: how often LVGL drew, how much of the screen, and where the time
// went - layout, drawing (render) and handing the picture to the screen (flush: the copy to the frame buffer, the SDL
// texture ...). A screen that is drawn whole at every frame shows up as "area 100%"; the biggest area names where.
#include <cstdint>
#include <string>
#include "lvgl.h"

namespace hml {

struct RenderStats {
    uint32_t frames = 0;                 // refreshes that drew something
    double   area_px = 0;                // pixels drawn, all frames
    double   layout_us = 0, render_us = 0, flush_us = 0;
    double   max_frame_us = 0;
    lv_area_t biggest{ 0, 0, -1, -1 };   // the biggest single area drawn
};

void render_stats_attach(lv_display_t* disp);      // listens to the display's refresh events
void render_stats_detach(lv_display_t* disp);
RenderStats render_stats_take();                   // what was counted since the last take, and starts again
std::string render_stats_line(const RenderStats& s, double seconds, lv_display_t* disp);  // "draw: ..." for the log

}  // namespace hml
