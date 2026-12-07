// When a PLC or another device does not answer: said on every screen, without the project doing anything.
//
// A driver whose connection is down (Driver::link_state() == 0) - or is there but its device was not read completely on
// it yet (Driver::link_read: the start, a reconnect - the values are the old ones) - for kCommGraceMs or more:
//   - a badge in the top right corner of the display: "No connection: <driver>, ..." (the system screens' language),
//     over every screen and popup. "comm_warning": false in project.json leaves it out (a project that shows its own
//     lamp, from status_tag). A tap folds it to a small symbol - it is never gone while the problem lasts, opens again
//     when something new goes wrong and after "comm_warning_reopen_min" minutes, has a place of its own on the system
//     screens and does not repeat what an alarm banner on the screen says: badge.hpp.
//   - the tags it feeds (Tag::feed_drivers: it reads them - a PLC map row ro / rw, an MQTT subscribe; not a tag it only
//     writes to or publishes) are drawn greyed at once (Ui::show_stale): an old value is not taken for the present one.
//   - tags sys.comm.down (how many drivers are down) and sys.comm.drivers (their names, ", ").
//   - the alarms that read a tag it feeds (tag, value_tag, suppress_tag) are "not checked" (Alarms::watch_unchecked: counted
//     in sys.alarm.unchecked, "Alarms not checked: n" on the badge and in an alarm banner / list with nothing else to
//     show), and a suppress tag of it does not suppress.
//
// A tag the connected device gives no value for - its read is refused (Tag::device_refused: a Modbus exception), or
// nothing came although the driver has read everything (two rounds; kNoValueMs for a driver that does not read in
// rounds) - held its initial value and was shown as good; an alarm on it waited for ever:
//   - it is greyed like an offline one, and the badge says "No value: <tag>, ..." (and "Alarms not checked: n" when
//     alarms watch such tags: Alarms::watch_unchecked - also in the log, and sys.alarm.unchecked)
//   - tags sys.comm.no_value (how many) and sys.comm.no_value_tags (the first names).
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
// The first driver of down that feeds the tag (Tag::feed_drivers), or ""
std::string comm_feed_down(const Tag& t, const std::vector<std::string>& down);

// The tags, and whether the badge is shown ("comm_warning" of project.json; null = yes).
// reopen_min: "comm_warning_reopen_min" - after how many minutes the sign opens again when it was folded (badge.hpp).
void comm_watch_configure(const json* comm_warning, const json* reopen_min = nullptr);
// The timer (main, after the drivers have started).
void comm_watch_start();
// One look (the timer; tests): which drivers are down, now (ms).
void comm_watch_poll(uint32_t now_ms);
// What there is to say now, a line for each kind ("" = nothing).
std::string comm_watch_text();

} // namespace hml
