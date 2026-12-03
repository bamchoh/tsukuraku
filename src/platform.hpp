// Display / input backend abstraction.
//
// Exactly one backend is compiled in, selected by CMake (-DHML_BACKEND=...):
//   sdl    - SDL2 window (Windows / Linux desktop / macOS), F5 = reload, Esc = quit
//   fbdev  - Linux framebuffer /dev/fbN + evdev input (Raspberry Pi console)
//   drm    - Linux DRM/KMS /dev/dri/cardN + evdev input (Raspberry Pi, needs libdrm)
#pragma once
#include <functional>
#include <string>
#include "lvgl.h"
#include "project.hpp"
#include "ui.hpp"

namespace hml::platform {

struct Callbacks {
    std::function<void()> reload;
    std::function<void()> quit;
    std::function<void()> restart;   // restart the application (SIGUSR2: a new version was deployed)
    std::function<void(bool)> fullscreen_changed;   // F11 switched full screen (the setting is kept)
};

// Create the display and the input devices. *kb_out receives the keyboard indev when
// the backend has one at init time (may stay nullptr). Returns nullptr on failure.
lv_display_t* init(const ProjectInfo& info, Callbacks cb, lv_indev_t** kb_out);

// Called once per main-loop iteration (signal polling etc.).
void poll();

// Save the current frame as a BMP file (test automation).
void screenshot(lv_display_t* disp, const std::string& path);

void deinit();

// "restart" action, called after everything has been shut down. Default means: reboot the
// machine on the Linux console backends (fbdev / drm), restart the application on the PC
// (SDL) backend. argv is the original command line (for re-launching). Does not return on
// success; returns false when nothing could be done.
bool restart(RestartTarget what, int argc, char** argv);

// Full screen (SDL on a desktop: Windows, X11, Wayland, macOS - not without a window, not on the console backends, where
// the screen is the display anyway). The project keeps its size: it is scaled to the screen with its proportions kept, the
// rest black, and touches and clicks still land where they are seen. F11 switches too.
bool can_fullscreen();
bool fullscreen();
bool set_fullscreen(bool on);        // false: this backend cannot (nothing changes)
// Where the window is as a window (not full screen), in desktop coordinates; false: no window that can be moved.
bool window_position(int& x, int& y);
// Move it there: kept on a display that is there and made to fit it (window_fit). Nothing without such a window.
void set_window_position(int x, int y);
const char* name();
const char* hint();   // human readable: how to reload / quit on this backend

} // namespace hml::platform
