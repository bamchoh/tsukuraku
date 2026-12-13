// When a PLC or another device does not answer: said on every screen, without the project doing anything.
//
// A driver whose connection is down (Driver::link_state() == 0) - or is there but its device was not read completely on
// it yet (Driver::link_read: the start, a reconnect - the values are the old ones) - for kCommGraceMs or more:
//   - a badge in the top right corner of the display: "No connection: <driver>, ..." (the system screens' language) -
//     "Connected, reading: <driver>, ..." while it is connected and reads its device for the first time on that
//     connection (a large project's first read; a connection that went again without a read is "No connection"),
//     over every screen and popup. "comm_warning": false in project.json leaves it out (a project that shows its own
//     lamp, from status_tag). A tap folds it to a small symbol - it is never gone while the problem lasts, opens again
//     when something new goes wrong and after "comm_warning_reopen_min" minutes, has a place of its own on the system
//     screens and does not repeat what an alarm banner on the screen says: badge.hpp.
//   - the tags it is the device of (Tag::device_driver: a PLC map row, an MQTT subscribe; not a tag it only publishes)
//     are drawn greyed at once (Ui::show_stale): an old value is not taken for the present one.
//   - tags sys.comm.down (how many drivers are down) and sys.comm.drivers (their names, ", ").
//   - the alarms that read a tag of it (tag, value_tag, suppress_tag) are "not checked" (Alarms::watch_unchecked: counted
//     in sys.alarm.unchecked, "Alarms not checked: n" on the badge and in an alarm banner / list with nothing else to
//     show), and a suppress tag of it does not suppress.
//
// A tag the connected device gives no value for - its read is refused (Tag::device_refused: a Modbus exception), or
// nothing came although the driver has read everything (two rounds; kNoValueMs for a driver that does not read in
// rounds) - held its initial value and was shown as good; an alarm on it waited for ever:
//   - it is greyed like an offline one, and the badge says "No value: <tag>, ..." (and "Alarms not checked: n" when
//     alarms watch such tags: Alarms::watch_unchecked - also in the log, and sys.alarm.unchecked)
//   - tags sys.comm.no_value (how many) and sys.comm.no_value_tags (the first names).
// A driver that is connected and read, but whose values were read too long ago (Driver::values_old_ms: no complete round
// of reading for more than 5 x poll_ms, at least 2 s, or the last round took longer - writes that keep coming and starve
// the reads, a device that answers slowly; #483):
//   - the tags it reads are greyed like an offline one, the alarms on them are "not checked" (one line in the log)
//   - the badge says "<driver>: values old (last read N s ago)"; tag sys.comm.old (how many drivers). Writes go on.
//   - a driver with several units (Driver::values_old_units, #523): unit by unit - the tags of the old units, the badge
//     names them ("line unit 2: values old ...", one line a driver), sys.comm.old still counts drivers.
//   - it ends when a round is read in time again.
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
// The tag's driver is connected but its values are old (as of the last comm_watch_poll). UI thread.
bool tag_values_old(const Tag& t);
// Its value is current: its device is connected and was read on this connection, gives a value for it, not an old one,
// and it was read once since the start - and so are the tags it is made from ("from"). A tag of the HMI: always (#749:
// a script's write made from it, and tag_ok() in Lua). UI thread.
bool tag_current(const Tag& t);
// The tag's device (Tag::device_driver) when it is one of down, or "" (also of a tag it is made from: Tag::sources)
std::string comm_device_down(const Tag& t, const std::vector<std::string>& down);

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
