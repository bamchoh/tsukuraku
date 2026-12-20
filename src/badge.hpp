// The runtime's own sign in the corner of the display: what comm_watch.hpp ("No connection", "No value", "Alarms not
// checked" - red) and write_watch.hpp ("Not sent" - orange) have to say, over every screen
// and popup. A line each, as wide as its text: 60 % of the width of the display and two lines at most, then dots.
//
// It can be put away, never switched off (a lost connection must be seen):
//   - a tap on it folds all of it to a small symbol in the same corner: the warning sign, with the number of problems
//     when there are several. A tap on the symbol opens it again. The tap does not reach what is under it.
//   - folded, it opens again by itself when something new goes wrong (another driver lost, a write not sent, a
//     connection lost again after it came back; not when the list only gets shorter), and after a time while the
//     problem lasts: "comm_warning_reopen_min" of project.json (default 10 minutes; 0 = only when something is new).
//   - what is folded or open is kept across the screens (in memory only).
//   - no double message: a driver whose "No connection" alarm (comm.<driver>, alarm.hpp) is what an alarm banner on
//     the screen shows now is left out of the line; when nothing else is to say only the symbol is shown. A tap on
//     the symbol shows all of it.
//   - on the runtime's own screens (the system settings, the login screen) the sign has a place of its own in the
//     header (a panel with "__badge_slot": true): the symbol, which covers nothing. The lines open under the header
//     with a tap on the symbol, or by themselves when something new goes wrong while such a screen is shown - and
//     fold again by themselves after kBadgeOwnScreenMs: there they lie over what a person works on.
//   - on a screen of the project the lines fold by themselves too, after kBadgeProjectScreenMs - the symbol in the
//     corner stays, and folded they open again as after a tap (something new, comm_warning_reopen_min). They stayed
//     until tapped: opened by something new or by the timer, they took the next tap of a button in the corner (#722).
//   - a project gives the sign a place of its own with a "comm_badge" widget (#722): on a screen with one, the sign is
//     there as on the runtime's own screens - the symbol in the widget, the lines under it for a few seconds.
//   - each line takes a tap for itself: beside a shorter line the tap goes to what is under it.
// UI thread.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "jsonutil.hpp"
#include "lvgl.h"

namespace hml {

constexpr uint32_t kBadgeReopenMin = 10;
constexpr uint32_t kBadgeOwnScreenMs = 6000;      // how long the lines stay open on one of the runtime's own screens
constexpr uint32_t kBadgeProjectScreenMs = 10000; // ... and on a screen of the project: then the symbol in the corner

enum class BadgeSource { Comm, Write };
struct BadgeLine {
    std::string text;       // the whole line
    std::string quiet;      // ... without what an alarm banner on the screen says already ("": it says all of it)
};

// What one source has to say now (no lines = nothing), and the names of its problems: one that was not there before
// opens the sign.
void badge_set(BadgeSource from, std::vector<BadgeLine> lines, const std::vector<std::string>& problems, uint32_t now_ms);
// "comm_warning_reopen_min" of project.json (null = kBadgeReopenMin).
void badge_configure(const json* reopen_min);
// The timer (main): the place on the screen that is shown, opening again after the time.
void badge_start();
// One look (the timer; tests), now (ms).
void badge_poll(uint32_t now_ms);
// A place for the symbol on a screen: in the header of one of the runtime's own screens (ui_widget.cpp:
// "__badge_slot"; the lines open under the header), or a "comm_badge" widget of the project (`header` false: the lines
// open under the widget, or above it when there is no room below).
void badge_slot(lv_obj_t* slot, bool header = true);
// An on-screen keyboard is open (ui_input.cpp): the lines and the corner symbol are put away so that nothing covers its
// band, and come back as render() decides when released. The symbols in the headers of the runtime's own screens stay.
void badge_hold(bool hold);
// Nothing is shown, nothing is remembered (a test).
void badge_reset();

// What is shown now (tests): the lines (nullptr = folded or nothing to say), the symbol (in the corner, or in the
// header of the screen that is shown; nullptr = none).
lv_obj_t* badge_lines();
lv_obj_t* badge_symbol();

} // namespace hml
