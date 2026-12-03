// A touch (SDL_FINGER*) made right for LVGL's SDL input driver, before LVGL sees it (SDL backend only).
//
// LVGL's driver (lv_sdl_mouse.c) takes a finger as the left mouse button, but
//  - it drops a finger whose windowID is not the one of its window (0 on some systems: then nothing happened), and
//  - it divides the position by the window's zoom although a finger's position is already a part of the window
//    (0..1): with "display": { "zoom": 2 } every touch landed at half the place.
// SDL usually makes mouse events of the first finger too; those were right, so a touch could press two places.
#pragma once

#if defined(HML_BACKEND_SDL)
#include <SDL2/SDL.h>
#include <algorithm>
#include <cstdint>

namespace hml {

// window_id: the id of the runtime's window; zoom: lv_sdl_window_get_zoom(). Returns whether the event was changed.
inline bool sdl_fix_finger(SDL_Event& ev, uint32_t window_id, float zoom)
{
    if(ev.type != SDL_FINGERDOWN && ev.type != SDL_FINGERUP && ev.type != SDL_FINGERMOTION) return false;
    bool changed = false;
#if SDL_VERSION_ATLEAST(2, 0, 12)
    if(window_id != 0 && ev.tfinger.windowID != window_id) { ev.tfinger.windowID = window_id; changed = true; }
#endif
    if(zoom > 0 && zoom != 1.0f) {
        // (LVGL computes resolution * x / zoom: x times zoom gives the place in the window)
        ev.tfinger.x *= zoom;
        ev.tfinger.y *= zoom;
        changed = true;
    }
    return changed;
}

// The window is larger than what is drawn in it (full screen: the project scaled with its proportions kept, black bars at the
// sides or at top and bottom): a finger's place, a part (0..1) of the window, made a part of the drawn area. SDL does this for
// the mouse itself (SDL_RenderSetLogicalSize), not for fingers. win_w / win_h: the window, draw_w / draw_h: the logical size.
inline bool sdl_letterbox_finger(SDL_Event& ev, int win_w, int win_h, int draw_w, int draw_h)
{
    if(ev.type != SDL_FINGERDOWN && ev.type != SDL_FINGERUP && ev.type != SDL_FINGERMOTION) return false;
    if(win_w <= 0 || win_h <= 0 || draw_w <= 0 || draw_h <= 0 || (win_w == draw_w && win_h == draw_h)) return false;
    const float scale = std::min(static_cast<float>(win_w) / static_cast<float>(draw_w), static_cast<float>(win_h) / static_cast<float>(draw_h));
    const float vw = static_cast<float>(draw_w) * scale, vh = static_cast<float>(draw_h) * scale;
    const float vx = (static_cast<float>(win_w) - vw) / 2, vy = (static_cast<float>(win_h) - vh) / 2;
    auto clamp01 = [](float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; };
    ev.tfinger.x = clamp01((ev.tfinger.x * static_cast<float>(win_w) - vx) / vw);
    ev.tfinger.y = clamp01((ev.tfinger.y * static_cast<float>(win_h) - vy) / vh);
    return true;
}
} // namespace hml
#endif
