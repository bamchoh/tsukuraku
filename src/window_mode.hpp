// Full screen or a window, for the runtime on a PC (SDL on Windows / a Linux desktop: platform::can_fullscreen()).
//
// Chosen on the device at System > Display ("Window" / "Full screen") or with F11, and kept for this project on this
// machine: project.local.json "window": { "fullscreen": true } (a deploy keeps it, as the other settings made on the
// device). The command line wins: --fullscreen / --window (also as "args" of hml_runtime.json).
#pragma once
#include <functional>
#include <string>
#include "jsonutil.hpp"

namespace hml {

// What the display can do (main binds the platform's functions; tests a fake one). Nothing bound: no full screen.
struct WindowModeBackend {
    std::function<bool()>     available;
    std::function<bool()>     fullscreen;
    std::function<bool(bool)> set;
};
void window_mode_bind(WindowModeBackend backend);

// At start, after the display exists: the local setting, or what the command line said (cmdline: -1 = nothing, 0 = a
// window, 1 = full screen). store: project.local.json.
void window_mode_start(const json* local, const std::string& store, int cmdline);
bool window_mode_available();
bool window_mode_fullscreen();
// Switch and keep it ("" or why not).
std::string window_mode_set(bool fullscreen);
// F11 switched: keep it.
void window_mode_switched(bool fullscreen);
// What is kept in the overlay for this choice (tests): the overlay json changed in place
void window_mode_store(json& overlay, bool fullscreen);

} // namespace hml
