// When a PLC or another device does not answer: said on every screen, without the project doing anything.
//
// A driver whose connection is down (Driver::link_state() == 0) for kCommGraceMs or more:
//   - a badge in the top right corner of the display: "No connection: <driver>, ..." (the system screens' language),
//     over every screen and popup; it does not take touches. "comm_warning": false in project.json leaves it out (a
//     project that shows its own lamp, from status_tag).
//   - the values its tags give are drawn greyed at once (Ui::show_stale): an old value is not taken for the present one.
//   - tags sys.comm.down (how many drivers are down) and sys.comm.drivers (their names, ", ").
//
// A tag the connected device gives no value for - its read is refused (Tag::device_refused: a Modbus exception), or
// nothing came although the driver has read everything (two rounds; kNoValueMs for a driver that does not read in
// rounds) - held its initial value and was shown as good; an alarm on it waited for ever:
//   - it is greyed like an offline one, and the badge says "No value: <tag>, ..." (and "Alarms not checked: n" when
//     alarms watch such tags: Alarms::watch_unchecked - also in the log, and sys.alarm.unchecked)
//   - tags sys.comm.no_value (how many) and sys.comm.no_value_tags (the first names).
// A write a driver did not send because the value does not fit its address (note_not_written, driver.hpp) is shown
// as a note at the bottom of the screen.
// Not in --check (nothing connects there).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "jsonutil.hpp"

namespace hml {

constexpr uint32_t kCommGraceMs = 3000;
constexpr uint32_t kNoValueMs = 10000;

class Tag;
// The device is connected and gives no value for this tag (as of the last comm_watch_poll). UI thread.
bool tag_no_value(const Tag& t);

// The tags, and whether the badge is shown ("comm_warning" of project.json; null = yes).
void comm_watch_configure(const json* comm_warning);
// The timer (main, after the drivers have started).
void comm_watch_start();
// One look (the timer; tests): which drivers are down, now (ms).
void comm_watch_poll(uint32_t now_ms);
// What the badge says now ("" = it is hidden).
std::string comm_watch_text();

} // namespace hml
