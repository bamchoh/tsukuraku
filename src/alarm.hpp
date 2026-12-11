// Alarms (アラームロギング): conditions on tags; every raise / clear / acknowledge is recorded.
//
//   "alarms": { "path": "logs/alarm.db", "retention_days": 90, "max_rows": 100000, "ack_level": 1,
//     "items": [ { "name": "temp_high", "tag": "temp", "condition": "gt", "value_tag": "temp_hi",
//                  "message": "Temperature high", "severity": "warning", "equipment": "Oven 1" },
//                { "name": "estop", "tag": "estop", "message": "Emergency stop", "severity": "critical" },
//                { "name": "info", "tag": "door", "ack": false } ] }
//
// condition: "true" (default: the tag is non-zero / non-empty), "false", "eq", "ne", "gt", "lt",
// "ge", "le" (also "==", "!=", ">", "<", ">=", "<="), compared with "value" or the live value of
// "value_tag". Table "alarm": ts, name, event ("raised" | "cleared" | "acked"), severity, message,
// value, user (who acknowledged). Evaluated on the UI thread when the tag changes.
//
// Acknowledge (確認): an alarm with "ack" (the default) stays in the list of current alarms until
// it is cleared AND acknowledged; "ack": false alarms leave it when they clear. "ack_level" is the
// user level needed to acknowledge (users; 0 = anybody). The state survives a restart: it is
// read back from the database.
//
// Suppression (ISA-18.2 / IEC 62682): an alarm is not raised while it is suppressed -
//   by design: "suppress_tag" / "suppress_condition" / "suppress_value" (compared as the alarm's own condition; the
//     machine stopped, a changeover: alarms that mean nothing then), or
//   by the operator: shelve(name, minutes) - for a time, then it comes back by itself ("shelvable": false on an item
//     forbids it; "shelve_level", "shelve_minutes" (the choices), "shelve_reasons" (one must be chosen) on the section).
// An active alarm that becomes suppressed is cleared (and a shelved one acknowledged by who shelved it). That its
// condition held while suppressed is recorded ("suppressed"), and so are "shelved" (value: "<until ms> <reason>") and
// "unshelved" (user "" = the time ran out). When the suppression ends and the condition holds, it is a new alarm.
// Shelving lasts over a restart. Shelved alarms stay in current() (shelved = true), not counted as active.
// It never ends later than its own length from now (a clock that was set back: Impl::cap_shelving).
//
// Flood: "flood_count" raises or more (default 10; 0 = off) within "flood_minutes" (default 10) is an alarm flood
// (ISA-18.2: about what one operator can handle; alarm_flood_reached is the one definition - the KPIs use it too). Alarms with "ack": false (messages, nothing to handle) are not counted. Recorded as "flood" / "flood_end" under the name "(flood)" (value: the
// raises in the window / during the flood); sys.alarm.flood is 1 meanwhile; the lists put the most severe and the
// oldest first, and mail is sent for the flood instead of every raise. It ends when the window holds less than half.
// First-out: alarms with the same "first_out" (a group name) - the first one raised while none of the group is
// current is marked first_out (the cause; the others came after it).
//
// Procedure: "procedure": { "steps": [ { "text": "Is valve V-3 open?", "image": "assets/proc/v3.png" }, "Clean the filter" ],
// "contact": "Maintenance, ext. 123" } on an item - what the operator can do before calling maintenance. Texts may be
// "@id" of the texts; images are files of the project. The lists mark such alarms; a tap on the mark opens it (alarm_view).
//
// No connection: every driver with a connection to lose (a PLC, a broker, an OPC UA server it reads) has an alarm of its
// own that the runtime adds to the items: "comm.<driver name>", "No connection: <driver name>", severity "critical",
// raised when the connection has been away for 5 s and cleared when it has been back for 5 s (a link that comes and
// goes is one alarm, not a flood). It is an alarm like the others: lists, banner, history, sound, mail, acknowledge.
// "comm_alarm" on the driver: false = none; or an object with what is different: "severity", "message", "delay_ms",
// "clear_delay_ms", "ack", "shelvable", "equipment", "first_out", "procedure" (as on an item). It watches the tag
// sys.comm.lost.<driver name> (1 = not connected now; comm_watch.hpp keeps it). Only with an "alarms" section.
// (Loss of communication was a badge only, which "comm_warning": false takes away: no sound, no mail, no row.)
//
// Held button: "held.<tag>", "<tag> is ON while nobody holds the button", severity "critical" - the "held_feedback" of a
// held button (held_feedback.hpp) is ON while none of the widgets that name it is held, for its after_ms. It clears when
// the tag goes OFF (not when the button is held again). Neither raised nor cleared while the tag has no value of the
// machine (watch_unchecked: not checked). Only with an "alarms" section.
//
// Tags kept up to date: sys.alarm.active (number of active alarms), sys.alarm.unacked (number not
// acknowledged), sys.alarm.shelved, sys.alarm.flood, sys.alarm.unchecked (alarms whose tag the connected device gives
// no value for), sys.alarm.latest (the message of the alarm to look at first: the most severe current one; among
// those an unacknowledged one; among those the newest; else ""), sys.alarm.latest_severity. See README.md ("アラーム").
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <functional>
#include "held_feedback.hpp"
#include "logdb.hpp"

namespace hml {

class Tag;

struct AlarmEvent {
    int64_t     ts_ms = 0;
    std::string name, event, severity, message, value, user;
};

// An alarm as the lists show it.
struct AlarmStatus {
    std::string name, message, severity, value, acked_by;
    std::string equipment;               // "equipment" of the item (texts resolved), "" when not given
    bool        active = false;
    bool        acked = true;            // nothing to acknowledge
    bool        need_ack = true;
    bool        shelved = false;         // by an operator, until shelved_until_ms
    bool        shelvable = true;
    bool        suppressed = false;      // by its suppress condition, now
    bool        first_out = false;       // the first of its first_out group (raised while none of the group was current)
    bool        has_procedure = false;   // "procedure" with at least one step
    int64_t     shelved_until_ms = 0;
    std::string shelved_by, shelve_reason;
    int64_t     raised_ms = 0, cleared_ms = 0, acked_ms = 0;
    uint64_t    seq = 0;                 // order of the raises within this run

    bool current() const { return active || !acked; }     // shown in the list of current alarms
};

// What the operator can do (texts resolved in the language now; image as written, relative to the project).
struct AlarmProcedureStep { std::string text, image; };
struct AlarmProcedure { std::vector<AlarmProcedureStep> steps; std::string contact; };
constexpr size_t kAlarmProcedureMaxSteps = 20;

// The defaults of the "alarms" section, in one place (the alarms and their statistics use them; review 3 MD11).
constexpr int kAlarmFloodCount = 10;                 // "flood_count"
constexpr int kAlarmFloodMinutes = 10;               // "flood_minutes"
inline std::vector<int> alarm_default_shelve_minutes() { return { 30, 60, 480 }; }    // "shelve_minutes"
// The start of an alarm flood: flood_count raises or more within the window (review 3 FR5: the runtime said "at
// least", the KPIs "more than"). flood_count <= 0: never.
inline bool alarm_flood_reached(int raises, int flood_count) { return flood_count > 0 && raises >= flood_count; }

class Alarms {
public:
    Alarms();
    ~Alarms();

    // Open the database, subscribe to the tags and evaluate every alarm once. The state from the
    // last run (active, acknowledged) is read back first, so an alarm that was active and stays
    // active is not recorded again. Returns the number of alarms.
    // drivers: "drivers" of the project - their "No connection" alarms are added (comm_alarm_items)
    // held: the "held_feedback" of the held buttons of the screens - their alarms are added (held_feedback.hpp)
    int  load(const json* section, const std::string& base_dir, bool read_only = false, const json* drivers = nullptr,
              const std::vector<HeldFeedback>* held = nullptr);
    void clear();

    bool   enabled() const;
    size_t count() const;
    bool   active(const std::string& name) const;
    std::vector<std::string> active_names() const;

    // The alarms that are active or not acknowledged, newest raise first.
    std::vector<AlarmStatus> current() const;
    std::optional<AlarmStatus> status(const std::string& name) const;
    size_t active_count() const;
    size_t unacked_count() const;
    // Changes whenever the state of an alarm changes (lists redraw when it differs).
    uint64_t generation() const;
    uint64_t counted() const;           // (tests) how often the alarms were counted for the sys.alarm.* tags
    int ack_level() const;
    std::vector<std::string> severities() const;           // used by the alarms, in definition order
    // "equipment" of an alarm as the project defines it now (texts resolved; "" = none or unknown).
    // The history has no column for it: its rows show what the alarm is set to now.
    std::string equipment_of(const std::string& name) const;
    // the procedure of an alarm (nullopt: unknown alarm, or it has none), and the project folder its images are in
    std::optional<AlarmProcedure> procedure(const std::string& name) const;
    const std::string& base_dir() const;

    // Acknowledge (records "acked" with the user). false: unknown, or nothing to acknowledge.
    bool ack(const std::string& name, const std::string& user);
    int  ack_all(const std::string& user);                 // returns how many were acknowledged

    // Shelve for `minutes` (1 .. 1440) / bring back now. false: unknown, not shelvable, already so, or a reason is
    // needed (shelve_reasons) and none of them was given.
    bool shelve(const std::string& name, int minutes, const std::string& user, const std::string& reason = "");
    bool unshelve(const std::string& name, const std::string& user);
    size_t shelved_count() const;
    int shelve_level() const;
    const std::vector<int>& shelve_minutes() const;        // the choices offered (default 30, 60, 480)
    const std::vector<std::string>& shelve_reasons() const;   // (empty: no reason asked)
    std::set<std::string> message_names() const;           // the alarms with "ack": false (messages)
    bool flood() const;                                     // an alarm flood now
    int  flood_count() const;                               // raises that make a flood (0 = off)
    int  flood_minutes() const;
    // the order of a flood: the most severe first, then the oldest (the first ones are the likely cause)
    static int severity_rank(const std::string& severity);

    // Alarms that cannot be checked (comm_watch.hpp calls it with what it knows, every half second):
    //  - no_value: the device is connected and gives no value for a tag of the alarm. Each is said once in the log (and
    //    once more when it is checked again).
    //  - away: the device of a tag of the alarm is not connected (for longer than the grace time). One line in the log
    //    for all of them. With "comm_alarm": false and the badge folded or off, "No alarms" stood on the screen while
    //    nothing could be checked (review 5, SAF10).
    //  - old: the device of a tag of the alarm is connected, but its values were read too long ago (Driver::values_old_units:
    //    writes that starve the reads, a slow device). One line in the log for all of them, as for away.
    // A tag of the alarm: "tag", "value_tag" and "suppress_tag" - a suppress tag without a value does not suppress.
    // sys.alarm.unchecked counts them, the badge of comm_watch shows the number, and an alarm_banner / alarm_list that
    // has nothing else to show says "Alarms not checked: n" instead of "No alarms". Returns how many.
    size_t watch_unchecked(const std::function<bool(const Tag&)>& no_value, const std::function<bool(const Tag&)>& away = nullptr,
                           const std::function<bool(const Tag&)>& old = nullptr);
    size_t unchecked_count() const;

    // A widget whose "held_feedback" is `tag` is held now (true) / none of them is any more (false): the Ui says so.
    void set_held(const std::string& tag, bool held);

    // The clock of the alarms, in ms since the epoch: the times of their events (raised, cleared, acknowledged, shelved),
    // shelving and the flood window; nullptr = the real one. --time sets it (renders that can be compared, #560); tests.
    // Delays (delay_ms, clear_delay_ms) are measured on the tick, not on this clock.
    void set_clock(std::function<int64_t()> now_ms);
    int64_t now_ms() const;                       // that clock now (the alarm widgets: history days, "shelved until")

    std::vector<AlarmEvent> query(int limit = 0, bool newest_first = false);
    // The history, newest first: events since since_ms (0 = all), of one severity ("" = all).
    std::vector<AlarmEvent> history(int limit, int offset, const std::string& severity = "", int64_t since_ms = 0);
    int64_t history_count(const std::string& severity = "", int64_t since_ms = 0);
    // CSV: time,name,event,severity,message,value,user. Empty path = next to the database.
    int64_t export_csv(std::string path = "");
    LogExport export_job(std::string path = "");       // (beside the UI: log_jobs.hpp)
    LogDb& db();
    // the stretches [stop, start) the runtime was off (the statistics do not count them as active)
    std::vector<std::pair<int64_t, int64_t>> off_periods(int64_t from_ms, int64_t to_ms);
    // Told about every event as it is recorded ("raised", "cleared", "acked"), on the UI thread.
    void set_listener(std::function<void(const AlarmEvent&)> fn);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

Alarms& alarms();

// The "No connection" alarms of the drivers, as items of the "alarms" section (see above): one for each driver that is
// enabled, has a connection to lose and does not say "comm_alarm": false. The check and the capabilities use it too.
json comm_alarm_items(const json* drivers);
// Has a driver of this "type" a connection to lose? (not "sim", not the OPC UA server)
bool driver_type_has_link(const std::string& type);
constexpr const char* kCommLostTagPrefix = "sys.comm.lost.";      // + the driver's name: 1 = not connected now
constexpr int kCommAlarmDelayMs = 5000;

// A message for one line of a list: control characters become spaces, at most max_bytes
// (cut at a UTF-8 character boundary, "…" appended).
std::string alarm_text_line(const std::string& s, size_t max_bytes = 200);

} // namespace hml
