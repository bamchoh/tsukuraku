// A write that did not reach its device is said on the screen, not only in the log (review 4, S1 and S14).
//
// A second badge in the top right corner of the display, under "No connection" (comm_watch.hpp), over every screen and
// popup; a tap folds both to a small symbol, and a write that is not sent after that opens them again (badge.hpp):
//   - "Release waiting to be sent: <tag>, ..." - the OFF of a button that is ON only while it is pressed ("on_release")
//     could not be sent: the driver keeps it and sends it first when the connection is back (driver.hpp). It stays for
//     as long as it waits: the PLC may still hold the ON.
//   - "Not sent: <tag> (<why>), ..." - a write was dropped or refused: no connection, the device refused it (a Modbus
//     exception, an end code), no answer, or the value does not fit its address (the driver did not send it; the log
//     says by how much). It stays for kWriteNoticeMs after the last one.
// It is shown also with "comm_warning": false (that is for a project with its own lamp for the connection; nothing in a
// project tells that one write was lost).
#pragma once
#include <cstdint>
#include <string>

namespace hml {

constexpr uint32_t kWriteNoticeMs = 10000;

// The timer (main, after the drivers have started).
void write_watch_start();
// One look (the timer; tests), now (ms, of millis()).
void write_watch_poll(uint32_t now_ms);
// What the badge says now ("" = it is hidden).
std::string write_watch_text();
// Nothing is shown, nothing is remembered (a test).
void write_watch_reset();

} // namespace hml
