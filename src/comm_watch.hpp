// When a PLC or another device does not answer: said on every screen, without the project doing anything.
//
// A driver whose connection is down (Driver::link_state() == 0) for kCommGraceMs or more:
//   - a badge in the top right corner of the display: "No connection: <driver>, ..." (the system screens' language),
//     over every screen and popup; it does not take touches. "comm_warning": false in project.json leaves it out (a
//     project that shows its own lamp, from status_tag).
//   - the values its tags give are drawn greyed at once (Ui::show_stale): an old value is not taken for the present one.
//   - tags sys.comm.down (how many drivers are down) and sys.comm.drivers (their names, ", ").
// Not in --check (nothing connects there).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "jsonutil.hpp"

namespace hml {

constexpr uint32_t kCommGraceMs = 3000;

// The tags, and whether the badge is shown ("comm_warning" of project.json; null = yes).
void comm_watch_configure(const json* comm_warning);
// The timer (main, after the drivers have started).
void comm_watch_start();
// One look (the timer; tests): which drivers are down, now (ms).
void comm_watch_poll(uint32_t now_ms);
// What the badge says now ("" = it is hidden).
std::string comm_watch_text();

} // namespace hml
