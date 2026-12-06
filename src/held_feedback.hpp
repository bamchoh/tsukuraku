// "Nobody holds the button, and the PLC's jog is still ON" (issue #452): a held button - a widget with "on_press" and
// "on_release" (a momentary / jog command) - may name the tag that tells whether the PLC's jog is active, apart from
// the tag it writes:
//
//   "held_feedback": "jog_active"
//   "held_feedback": { "tag": "jog_active", "after_ms": 2000, "enabled": true }
//
// When none of the widgets that name that tag is held and the tag has been ON (true / not 0) for after_ms (default
// 2000), the project's alarm "held.<tag>" is raised: "<tag> is ON while nobody holds the button", severity critical
// (alarm.cpp, as the "No connection" alarm of a driver; only in a project with an "alarms" section). It is checked
// always, not only after a reconnect. It clears when the tag goes OFF - a press of the button does not clear it (the
// PLC still says ON: the fault is not gone because a finger is on the button). While the tag has no value of the
// machine (its device away, nothing read yet, refused) it is neither raised nor cleared: "not checked", as any alarm.
// "enabled": false (or "held_feedback": false) switches it off for that widget and keeps the tag - a site that jogs
// from another panel too. Several widgets on one tag: one alarm; the shortest after_ms of those that are enabled.
// A tag with a template parameter ("${...}") is not checked (--check advises to name the tag itself). The screens are
// read again at every build of them (F5, "reload"): the alarms follow (Project::reload_held_alarms). As soon as the
// driver of the tag loses its link the tag counts as without a value, until the device was read again after the
// reconnect - the last value from before is not the PLC's now.
// This is a sign for the operator. What stops the motion when the HMI goes away is the PLC's watchdog (heartbeat).
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "jsonutil.hpp"

namespace hml {

constexpr int kHeldFeedbackMs = 2000;                    // "after_ms" of "held_feedback"
constexpr const char* kHeldAlarmPrefix = "held.";        // + the feedback tag: the name of its alarm

struct HeldFeedback {
    std::string tag;
    uint32_t    after_ms = kHeldFeedbackMs;
    bool        enabled = true;
};

// The value of "held_feedback" of a widget (a tag name, or { "tag", "after_ms", "enabled" }). nullopt: false, no tag,
// or not one of those. (Whether the widget is a held button is the caller's: on_press and on_release.)
std::optional<HeldFeedback> parse_held_feedback(const json& v);

// The "held_feedback" alarms of a project as items of the "alarms" section: one for each tag that an enabled widget
// names (alarm.cpp adds them, as the "No connection" alarms of the drivers).
json held_feedback_alarm_items(const std::vector<HeldFeedback>& uses);
// The message of the alarm of `tag`, in the language of the system screens now / in `lang`.
std::string held_feedback_message(const std::string& tag);
std::string held_feedback_message_in(const std::string& lang, const std::string& tag);

} // namespace hml
