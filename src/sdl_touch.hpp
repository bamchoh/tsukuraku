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

} // namespace hml
#endif
