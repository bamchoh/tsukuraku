// Full screen or a window, for the runtime on a PC (SDL on Windows / a Linux desktop: platform::can_fullscreen()).
//
// Chosen on the device at System > Display ("Window" / "Full screen") or with F11, and kept for this project on this
// machine: project.local.json "window": { "fullscreen": true } (a deploy keeps it, as the other settings made on the
// device). The command line wins: --fullscreen / --window (also as "args" of hml_runtime.json).
//
// Where the window is, too (review 3 PCP5): moved by the person, its place is kept at the end ("window": { "x", "y" })
// and it opens there the next time - on that display, so full screen goes to the display the window was on (move the
// window to the other monitor, F11). A place on a display that is not there any more: the first display.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "jsonutil.hpp"

namespace hml {

// What the display can do (main binds the platform's functions; tests a fake one). Nothing bound: no full screen.
struct WindowModeBackend {
    std::function<bool()>     available;
    std::function<bool()>     fullscreen;
    std::function<bool(bool)> set;
    std::function<bool(int&, int&)> position;      // where the window is (as a window, not full screen); false: none
    std::function<void(int, int)>   move;          // put it there (kept on a display that is there)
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
// ---- the keys of a keyboard at the device (platform_sdl.cpp asks here before it acts)
// A runtime that was started in full screen - the device's setting (System > Display, kept) or --fullscreen - is a
// kiosk: the HMI is all there is on that screen. There F11 (to a window) and Esc (quit, in a window) are for whoever
// may open the system settings (users.system_level), as "Window" of System > Display is: F11 and then Esc ended the
// HMI, with its alarms, for anybody with a keyboard or a scanner that types. Without "users" nothing is restricted,
// here as everywhere. Started in a window (a developer's PC), the keys are free as before.
bool window_mode_kiosk();                        // started in full screen
bool window_key_f11(bool fullscreen_now);        // may F11 switch now? (to full screen: always)
enum class EscKey { Nothing, CancelEdit, Quit };
// Esc: never in full screen; a text field that is edited: the edit is cancelled; in a window: quit - unless a kiosk
// asks for the level (above).
EscKey window_key_esc(bool fullscreen_now, bool editing_text);
// The runtime ends because of Esc or because its window was closed: into the operation log.
void window_quit_record();
// What is kept in the overlay for this choice (tests): the overlay json changed in place
void window_mode_store(json& overlay, bool fullscreen);
// At the end: the place of the window kept, when it was moved.
void window_mode_stop();

// A rectangle in the coordinates of the desktop (all displays).
struct WindowRect { int x = 0, y = 0, w = 0, h = 0; };
struct WindowBorders { int top = 0, left = 0, bottom = 0, right = 0; };   // the frame around the inside (the title bar: top)
// Where a window whose inside is want (its top left corner at want.x, want.y) goes: on the display that has that corner,
// else in the middle of the first one; smaller - proportions kept - when it does not fit; moved so that all of it, the
// title bar too, is on that display. displays: their usable areas (without the task bar). (Review 3 PCP3: a project
// larger than the screen opened with its title bar off the screen.)
WindowRect window_fit(WindowRect want, const std::vector<WindowRect>& displays, WindowBorders b);

} // namespace hml
