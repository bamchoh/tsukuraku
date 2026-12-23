// Alarm widgets on the screens (see alarm.hpp for the alarms themselves).
//
//   { "type": "alarm_list", "w": "100%", "h": 300,
//     "mode": "current",          // "current" (active / not acknowledged) | "history" (events, newest first)
//     "rows": 50,                 // current: most rows shown; history: rows per page (default 20)
//     "row_height": 40,           // >= 40 px is easy to touch
//     "columns": ["time", "severity", "message", "state"],   // any of them, in this order
//     "ack_on_tap": true,         // current: a tap on a row acknowledges that alarm
//     "severity": "",             // only this severity ("" = all; history: also chosen on the widget)
//     "days": 0,                  // history: only the last N days (0 = all)
//     "labels": { "unacked": "UNACK", "active": "ACTIVE", "cleared": "CLEARED", "empty": "No alarms", ... } }
//
//   "procedure": true            // (both) alarms with a procedure get a mark at the end of the row; a tap on it opens it
//
//   { "type": "alarm_banner", "w": "100%", "h": 36, "blink": true, "ack_on_tap": false,
//     "labels": { "idle": "No alarms", "more": "+%d more" } }   ("more" only when written; else "(+2)")
//     The alarm to look at first - the most severe; of those an unacknowledged one; of those the newest - with the number of others;
//     it blinks while something is not acknowledged. Its own on_click (e.g. goto the alarm
//     screen) works as on any widget.
//
// Acknowledging needs the "ack_level" of the alarms section; a user below it gets the login
// screen. Every acknowledge is recorded in the alarm log and in the operation log.
// Actions: { "action": "call", "fn": "alarm.ack", "arg": "<name>" } ("" = the newest one not
// acknowledged), { "action": "call", "fn": "alarm.ack_all" }.
#pragma once
#include <string>
#include "lvgl.h"
#include "jsonutil.hpp"

namespace hml {

// The columns an alarm_list can show (its "columns"), one list for the widget and for --check: the check knew no
// "equipment" and refused it, so an AI that read the check took the column away (#560).
inline constexpr const char* kAlarmListColumns[] = { "time", "severity", "equipment", "message", "state" };

lv_obj_t* build_alarm_list(lv_obj_t* parent, const json& w);
lv_obj_t* build_alarm_banner(lv_obj_t* parent, const json& w);
// An alarm banner that is seen now (on the screen that is shown or an open popup) shows this alarm: the sign in the
// corner (badge.hpp) does not say "No connection" a second time next to it.
bool alarm_banner_shows(const std::string& alarm);
// The banners show the alarms of this moment, not of their last look (every 250 ms). For a scenario's "press" only: it
// presses at once after an alarm came. On the device a press must never acknowledge an alarm nobody has seen yet.
void alarm_banners_refresh();
// The message of an alarm as it is shown now. The runtime's own alarm "No connection: <driver>" (alarm.hpp; its name is
// "comm.<driver>") gets its words when the alarms are loaded, in the language of the system screens at that moment -
// and kept it: after "English" was chosen the banner, the list and the history went on saying it in Japanese, the one
// alarm a person must be able to read (review 5, U3). Where it is shown, those words - in whichever language they were
// made or recorded - are said in the language of now. A message the project gave the alarm itself is left as it is.
// The same for "held.<tag>": "<tag> is ON while nobody holds the button" (held_feedback.hpp).
std::string alarm_message_shown(const std::string& name, const std::string& message);
// When a shelving ends, as the list shows it: "14:30" today, with the day when it is another one.
std::string shelved_until_text(int64_t until_ms, int64_t now_ms);

// Acknowledge as the operator: checks the level (opens the login screen if it is too low) and
// records it. name "" = every alarm that is not acknowledged. Returns how many were acknowledged.
int ack_alarms_as_operator(const std::string& name, bool all = false);

// Shelve an alarm (or bring a shelved one back): checks the shelve level (login screen if too low), then a dialog over
// the screen offers the times of alarms.shelve_minutes (and a reason of shelve_reasons). Recorded in the operation log.
// name "" = the newest alarm that is not acknowledged, else the newest active one.
void open_shelve_dialog(const std::string& name);

// The procedure of an alarm ("procedure" of its item): its steps one page at a time (text and picture), the contact,
// Back / Next / Done. Recorded in the operation log (opened, done). name "" = the newest unacknowledged alarm that
// has one, else the newest active one. Nothing happens for an alarm without a procedure.
void open_alarm_procedure(const std::string& name);

// Register the alarm.ack / alarm.ack_all / alarm.shelve / alarm.procedure actions.
void register_alarm_actions();

} // namespace hml
