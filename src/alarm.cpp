#include "alarm.hpp"
#include <cmath>
#include <algorithm>
#include <map>
#include <set>
#include <cstdlib>
#include <tuple>
#include "tag.hpp"
#include "driver.hpp"
#include "texts.hpp"
#include "util.hpp"
#include "lvgl.h"
#include "run_log.hpp"
#include "system_i18n.hpp"
#include <deque>

namespace hml {
namespace {

enum class Cond { True, False, Eq, Ne, Gt, Lt, Ge, Le };

struct Alarm {
    std::string name, message, severity, equipment;
    std::vector<AlarmProcedureStep> steps;  // "procedure" (texts as written: resolved when shown)
    std::string contact;
    Tag*        tag = nullptr;
    Cond        cond = Cond::True;
    bool        value_is_str = false;
    double      value_num = 0;
    std::string value_str;
    Tag*        value_tag = nullptr;
    bool        need_ack = true;
    // A signal that wavers around the limit raised an alarm again and again (14 to acknowledge in 30 s). delay_ms: the
    // condition must hold that long before it is raised; clear_delay_ms: gone that long before it is cleared; deadband:
    // once raised, a comparison clears only that far back over the limit.
    uint32_t    delay_ms = 0, clear_delay_ms = 0;
    double      deadband = 0;
    bool        pending = false, pending_to = false;   // a change waits for its delay
    uint32_t    pending_since = 0;

    // suppressed by design while suppress_tag meets its condition
    Tag*        sup_tag = nullptr;
    Cond        sup_cond = Cond::True;
    bool        sup_is_str = false;
    double      sup_num = 0;
    std::string sup_str;
    bool        shelvable = true;
    std::string first_out_group;            // "first_out"
    bool        first_out = false;
    // shelved by an operator
    bool        shelved = false;
    int64_t     shelved_until = 0;
    int64_t     shelve_ms = 0;              // for how long it was shelved (never ends later than now + this: cap_shelving)
    std::string shelved_by, shelve_reason;
    bool        unchecked_said = false;     // "is not checked" is in the log (Alarms::watch_unchecked)
    // The suppress tag has no value of the machine: its device is away, or gives none for it (Alarms::watch_unchecked
    // says so, every half second). It does not suppress then - see suppressed_by_state.
    bool        sup_missing = false;
    bool        hit = false;                // the condition held while suppressed: recorded once until it goes

    // state
    bool        active = false;
    bool        acked = true;
    int64_t     raised_ms = 0, cleared_ms = 0, acked_ms = 0;
    uint64_t    seq = 0;                    // order of the raises (several can share a millisecond)
    std::string acked_by, value;
    bool        held = false;               // active at the last stop, not by the tag's first value: kept (see start)
    bool        settling = false;           // raised by the initial value of a tag no driver reads: waits kSettleMs (start)
    bool        waited = false;             // held while its tags waited (Impl::waiting): looked at as soon as they do not
    // the alarm of a held button's "held_feedback" (held_feedback.hpp): its tag is ON while nobody holds the button
    bool        held_watch = false;
    bool        pressed = false;            // ... a widget that names its tag is held now (Alarms::set_held)
    bool        no_value = false;           // ... its tag has no value of the machine now (Alarms::watch_unchecked)
    bool        link_stale = false;         // ... the tag's device is down, or has not read again since it came / since
                                            //     the alarm was loaded (feedback_stale: as said at the last look)
    struct LinkSeen { uint64_t epoch = 0, polls = 0; bool known = false; };
    LinkSeen    seen;                       // ... the device's connection last seen and its reads then

    bool current() const { return active || !acked; }

    // A comparison with a value that is not a number (NaN from a PLC: a broken sensor) is not "normal": every compare
    // with NaN is false, so a "high" alarm cleared and a "low" one never came. The alarm keeps its state then.
    bool not_a_number() const
    {
        if(cond == Cond::True || cond == Cond::False) return false;
        const Value v = tag->get();
        if(v.is_string()) return false;
        if(!std::isfinite(v.as_number())) return true;
        if(value_tag) { const Value o = value_tag->get(); return !o.is_string() && !std::isfinite(o.as_number()); }
        return false;
    }
    bool        nan_said = false;           // "is not a number" was written to the log (once until a number comes)

    bool evaluate() const
    {
        Value v = tag->get();
        // held button: ON and nobody holds it. While it is held the alarm stays as it is - it clears when the tag goes
        // OFF, not because a finger is on the button again (the PLC still says ON)
        if(held_watch) return v.truthy() && (!pressed || active);
        if(cond == Cond::True) return v.truthy();
        if(cond == Cond::False) return !v.truthy();
        bool str = false;
        double a = v.as_number(), b = value_num;
        std::string sa, sb;
        if(value_tag) {
            Value o = value_tag->get();
            if(v.is_string() && o.is_string()) { str = true; sa = v.str; sb = o.str; }
            else b = o.as_number();
        }
        else if(value_is_str && v.is_string()) { str = true; sa = v.str; sb = value_str; }
        if(str) return cond == Cond::Eq ? sa == sb : cond == Cond::Ne ? sa != sb : false;
        // (active: it stays until the value is deadband back over the limit)
        const double back = active ? deadband : 0;
        switch(cond) {
            case Cond::Eq: return a == b;
            case Cond::Ne: return a != b;
            case Cond::Gt: return a > b - back;
            case Cond::Lt: return a < b + back;
            case Cond::Ge: return a >= b - back;
            case Cond::Le: return a <= b + back;
            default: return false;
        }
    }

    // A suppress tag that holds no value of the machine - its address is refused, its driver is away, nothing was read
    // yet - does not suppress: it held its initial 0 (or the last value from before the connection went), and with
    // "suppress_condition": "false" (suppressed while the machine is NOT running) a critical alarm never came, without
    // a word (review 5, SAF5). The alarm is raised as if it had no suppress tag, and counts as "not checked".
    bool sup_has_no_value() const { return sup_tag && (sup_missing || sup_tag->device_refused()); }
    bool suppressed_by_state() const
    {
        if(!sup_tag || sup_has_no_value()) return false;
        const Value v = sup_tag->get();
        if(sup_cond == Cond::True) return v.truthy();
        if(sup_cond == Cond::False) return !v.truthy();
        if(sup_is_str && v.is_string()) return sup_cond == Cond::Eq ? v.str == sup_str : sup_cond == Cond::Ne ? v.str != sup_str : false;
        const double a = v.as_number(), b = sup_num;
        switch(sup_cond) {
            case Cond::Eq: return a == b;
            case Cond::Ne: return a != b;
            case Cond::Gt: return a > b;
            case Cond::Lt: return a < b;
            case Cond::Ge: return a >= b;
            case Cond::Le: return a <= b;
            default: return false;
        }
    }
    bool blocked() const { return shelved || suppressed_by_state(); }

    AlarmStatus status() const
    {
        AlarmStatus s;
        s.name = name; s.message = texts().resolve(message); s.severity = severity; s.value = value; s.acked_by = acked_by;
        s.equipment = equipment.empty() ? "" : texts().resolve(equipment);
        s.active = active; s.acked = acked; s.need_ack = need_ack;
        s.shelved = shelved; s.shelvable = shelvable; s.suppressed = suppressed_by_state(); s.first_out = first_out;
        s.has_procedure = !steps.empty();
        s.shelved_until_ms = shelved_until; s.shelved_by = shelved_by; s.shelve_reason = shelve_reason;
        s.raised_ms = raised_ms; s.cleared_ms = cleared_ms; s.acked_ms = acked_ms; s.seq = seq;
        return s;
    }
};

// The number an alarm's "value" / "suppress_value" written as a text compares with, for a tag that is no text. "true" / "on"
// / "yes" are 1 and "false" / "off" / "no" 0, in any case: the designer's value field writes what is typed as a text, and
// atof made "true" 0 - `eq "true"` on a bool tag was raised when the tag was false (#720). Else the number at its start.
static double text_number(const std::string& text, const Tag* tag)
{
    if(tag && tag->type() != TagType::String) {
        for(const char* w : { "true", "on", "yes" }) if(iequals(text, w)) return 1;
        for(const char* w : { "false", "off", "no" }) if(iequals(text, w)) return 0;
    }
    return std::atof(text.c_str());
}

bool parse_cond(const std::string& s, Cond& out)
{
    static const struct { const char* a; const char* b; Cond c; } tbl[] = {
        { "true", "on", Cond::True }, { "false", "off", Cond::False }, { "eq", "==", Cond::Eq }, { "ne", "!=", Cond::Ne },
        { "gt", ">", Cond::Gt }, { "lt", "<", Cond::Lt }, { "ge", ">=", Cond::Ge }, { "le", "<=", Cond::Le },
    };
    for(const auto& t : tbl) if(iequals(s, t.a) || s == t.b) { out = t.c; return true; }
    return false;
}

void set_sys_tag(const std::string& name, TagType type, const Value& v)
{
    Tag* t = tags().find(name);
    if(!t) tags().create(name, type, &v, false, 0, 0);
    else t->set(v, nullptr);
}

AlarmEvent to_event(const LogRow& r)
{
    // [id, ts, name, event, severity, message, value, user]
    return { r[1].i, r[2].s, r[3].s, r[4].s, r[5].s, r.size() > 6 ? r[6].str() : "", r.size() > 7 ? r[7].str() : "" };
}

} // namespace

struct Alarms::Impl {
    LogDb db{ "alarm log", "alarm", { { "name", "TEXT NOT NULL" }, { "event", "TEXT NOT NULL" }, { "severity", "TEXT NOT NULL" },
                                      { "message", "TEXT NOT NULL" }, { "value", "TEXT" }, { "user", "TEXT" } }, "name, ts" };
    std::vector<std::unique_ptr<Alarm>> items;
    std::string base_dir;                       // the project folder (images of the procedures)
    uint64_t gen = 1;
    uint64_t seq = 0;
    int      ack_level = 0;
    int      shelve_level = 0;
    std::vector<int> shelve_minutes = alarm_default_shelve_minutes();
    std::vector<std::string> shelve_reasons;
    lv_timer_t* shelve_timer = nullptr;         // brings shelved alarms back when their time is up
    std::function<int64_t()> clock;             // (tests)
    size_t   unchecked = 0;                     // alarms whose tag the device gives no value for (watch_unchecked)
    // flood
    int      flood_count = kAlarmFloodCount, flood_minutes = kAlarmFloodMinutes;
    std::deque<int64_t> raises;                 // the raises in the window
    bool     flood = false;
    int      flood_raised = 0;
    lv_timer_t* flood_timer = nullptr;
    int64_t now() const { return clock ? clock() : LogDb::now_ms(); }
    lv_timer_t* hold_timer = nullptr;
    lv_timer_t* delay_timer = nullptr;          // looks at the alarms whose change waits for a delay
    uint32_t    hold_since = 0;
    // read from a PLC (it has answered by now: no need to wait for kHoldMs)
    static bool device_read(const Alarm& a) { return a.tag->device_fed() || (a.value_tag && a.value_tag->device_fed()); }
    RunLog runs;                             // when it was running (the statistics leave the rest out)

    std::function<void(const AlarmEvent&)> listener;

    void record(Alarm& a, int64_t ts, const char* event, const std::string& user = "") { record_value(a, ts, event, a.value, user); }
    void record_value(Alarm& a, int64_t ts, const char* event, const std::string& value, const std::string& user)
    {
        const std::string message = texts().resolve(a.message);
        db.add(ts, { a.name, event, a.severity, message, value, user });
        if(listener) {
            AlarmEvent e;
            e.ts_ms = ts; e.name = a.name; e.event = event; e.severity = a.severity; e.message = message; e.value = value; e.user = user;
            listener(e);
        }
    }

    // The sys.alarm.* tags are counted from all alarms. That was done after every alarm that changed: 4000 alarms on
    // one trip bit stalled the HMI for a second, 10 000 for six, at every raise and every clear (review 5 P2). While
    // several alarms are looked at in a row - a pass of the tags, a timer that walks them - it is done once, after them.
    int  batch = 0;
    bool in_pass = false, stale = false;
    struct Batch {
        Impl& m;
        explicit Batch(Impl& impl) : m(impl) { m.batch++; }
        ~Batch() { if(--m.batch == 0 && m.stale && !m.in_pass) m.settle(); }
    };
    void pass_end() { in_pass = false; if(stale && batch == 0) settle(); }
    // an alarm of a group that was there (raised or not acknowledged, not shelved) when it was looked at last: while it
    // still is, a new alarm of the group is not the first (no walk through all alarms for every raise)
    std::map<std::string, const Alarm*> first_out_witness;

    void changed()
    {
        gen++;
        if(batch > 0 || in_pass) { stale = true; return; }
        settle();
    }

    uint64_t counted = 0;
    void settle()
    {
        stale = false;
        counted++;
        size_t active = 0, unacked = 0, shelved = 0;
        // the one to look at first: the most severe; of those an unacknowledged one; of those the newest (it was the
        // newest unacknowledged whatever it was - a warning hid a critical alarm that came before it)
        const Alarm* latest = nullptr;
        for(const auto& a : items) {
            if(a->shelved) shelved++;
            if(a->active) active++;
            if(!a->acked) unacked++;
            if(!a->current()) continue;
            auto rank = [](const Alarm* x) { return std::make_tuple(Alarms::severity_rank(x->severity), !x->acked ? 1 : 0, x->raised_ms, x->seq); };
            if(!latest || rank(a.get()) > rank(latest)) latest = a.get();
        }
        set_sys_tag("sys.alarm.active", TagType::Int, Value::number(static_cast<double>(active), TagType::Int));
        set_sys_tag("sys.alarm.unacked", TagType::Int, Value::number(static_cast<double>(unacked), TagType::Int));
        set_sys_tag("sys.alarm.shelved", TagType::Int, Value::number(static_cast<double>(shelved), TagType::Int));
        set_sys_tag("sys.alarm.flood", TagType::Int, Value::number(flood ? 1 : 0, TagType::Int));
        set_sys_tag("sys.alarm.unchecked", TagType::Int, Value::number(static_cast<double>(unchecked), TagType::Int));
        set_sys_tag("sys.alarm.latest", TagType::String, Value::string(latest ? texts().resolve(latest->message) : ""));
        set_sys_tag("sys.alarm.latest_severity", TagType::String, Value::string(latest ? latest->severity : ""));
    }

    // the tags of the alarm still hold their initial values: the PLC has not answered since the start
    // (the suppress tag too, for the moment the start takes: an alarm that is suppressed was raised until its suppress
    // tag was read. Not once it is known to have no value - the alarm waited for ever: suppressed_by_state)
    static bool waiting(const Alarm& a)
    {
        return a.tag->waiting_for_device() || (a.value_tag && a.value_tag->waiting_for_device())
               || (a.sup_tag && a.sup_tag->waiting_for_device() && !a.sup_has_no_value());
    }
    bool away_said = false;                     // "not checked: no connection" is in the log (watch_unchecked)
    bool old_said = false;                      // "not checked: the values are old" is in the log (watch_unchecked)

    // Held button: the feedback holds no value of the machine as soon as its driver's link is down - not only after the
    // grace time of comm_watch (watch_unchecked): the last value read before the connection went is not the PLC's now,
    // and an alarm on it is a false one. After a reconnect it waits for a complete read of the device (a driver that
    // reads in rounds), since the tag holds the value from before until then.
    // The first look (the alarm was just loaded - the HMI started, F5) does not know what was read before: it waits for
    // a complete read from then (as after a reconnect), and the look of the delay timer evaluates the tag when it came -
    // the PLC that holds the jog while the HMI starts again is the case the alarm is for. The tag's device
    // (Tag::device_driver) is looked at. Sets a.link_stale.
    static bool feedback_stale(Alarm& a)
    {
        const std::string name = a.tag->device_driver();
        Driver* d = nullptr;
        if(!name.empty()) for(Driver* x : drivers().all()) if(x->name() == name) { d = x; break; }
        bool stale = false;
        if(d && d->link_state() >= 0) {
            Alarm::LinkSeen& s = a.seen;
            // (down: the reads so far are from before; the connection that comes next is epoch + 1 - a read after it counts)
            if(d->link_state() == 0) { s = { d->link_epoch() + 1, d->link_polls(), true }; stale = true; }
            else {
                if(!s.known || d->link_epoch() != s.epoch) s = { d->link_epoch(), d->link_polls(), true };
                stale = d->link_polls_cyclically() && d->link_polls() <= s.polls;
            }
        }
        a.link_stale = stale;
        return stale;
    }
    // (the delay timer: a link that went or came is looked at every 200 ms - no tag changes then)
    void watch_links()
    {
        for(auto& a : items) {
            if(!a->held_watch || a->held) continue;
            const bool was = a->link_stale;
            if(feedback_stale(*a) == was) continue;
            update(*a);
        }
    }

    void update(Alarm& a)
    {
        // (a write of the HMI side, an initial value: not the machine's. A tag a script wrote from initial values (#718)
        // may be written again with the same value once they came - no change is told: watch_unchecked looks)
        if(waiting(a)) { a.held = true; a.waited = true; return; }
        a.held = false;                         // (a value came: the alarm follows it from now on)
        a.waited = false;
        a.settling = false;
        if(a.not_a_number()) {
            a.pending = false;
            if(!a.nan_said) HML_WARN("alarm '%s': the value of '%s' is not a number: the alarm keeps its state until a number comes", a.name.c_str(), a.tag->name().c_str());
            a.nan_said = true;
            return;
        }
        a.nan_said = false;
        // (held button: the tag has no value of the machine - its device is away, it is refused: not checked, neither
        // raised nor cleared; the delay starts again when a value comes)
        if(a.held_watch && (a.no_value || a.tag->device_refused() || feedback_stale(a))) { a.pending = false; return; }
        bool now = a.evaluate();
        const bool blocked = a.blocked();
        // not raised while suppressed; that the condition held is recorded (after a clear it causes), once until it goes
        const bool note = blocked && now && !a.hit;
        if(blocked) { a.hit = now; now = false; }
        else a.hit = false;
        auto noted = [&] { if(note) record_value(a, this->now(), "suppressed", a.tag->get().format(), a.shelved ? a.shelved_by : ""); };
        if(now == a.active) { a.pending = false; noted(); return; }
        if(const uint32_t d = now ? a.delay_ms : a.clear_delay_ms; d > 0 && !blocked) {
            if(!a.pending || a.pending_to != now) { a.pending = true; a.pending_to = now; a.pending_since = lv_tick_get(); }
            if(lv_tick_elaps(a.pending_since) < d) return;          // (the delay timer looks again)
        }
        a.pending = false;
        const int64_t ts = this->now();
        a.active = now;
        a.value = a.tag->get().format();
        if(now) {
            a.raised_ms = ts;
            a.seq = ++seq;
            // first-out: the first of its group, when none of the group is there yet
            if(!a.first_out_group.empty()) {
                const Alarm*& witness = first_out_witness[a.first_out_group];
                bool other = witness && witness != &a && witness->current() && !witness->shelved;
                if(!other)
                    for(const auto& b : items)
                        if(b.get() != &a && b->first_out_group == a.first_out_group && b->current() && !b->shelved) { other = true; witness = b.get(); break; }
                a.first_out = !other;
                if(!other) witness = &a;
            }
            a.acked = !a.need_ack;              // a new occurrence has to be acknowledged again
            a.acked_ms = 0;
            a.acked_by.clear();
        }
        else a.cleared_ms = ts;
        record(a, ts, now ? "raised" : "cleared");
        noted();
        if(now && a.need_ack) note_raise();         // ("ack": false is a message for the record, nothing to handle)
        changed();
    }

    // ---- flood: the raises within the window
    void prune()
    {
        const int64_t from = now() - static_cast<int64_t>(flood_minutes) * 60000;
        while(!raises.empty() && raises.front() < from) raises.pop_front();
    }
    void record_flood(const char* event, int value)
    {
        const int64_t ts = now();
        const std::string msg = vformat(sys_text(event == std::string("flood") ? "Alarm flood: %d alarms in %d min" : "Alarm flood over: %d alarms").c_str(),
                                        value, flood_minutes);
        db.add(ts, { "(flood)", event, "flood", msg, std::to_string(value), "" });
        if(listener) {
            AlarmEvent e;
            e.ts_ms = ts; e.name = "(flood)"; e.event = event; e.severity = "flood"; e.message = msg; e.value = std::to_string(value);
            listener(e);
        }
    }
    void note_raise()
    {
        if(flood_count <= 0) return;
        raises.push_back(now());
        prune();
        if(flood) { flood_raised++; return; }
        if(!alarm_flood_reached(static_cast<int>(raises.size()), flood_count)) return;
        flood = true;
        flood_raised = static_cast<int>(raises.size());
        HML_INFO("alarms: an alarm flood - %d alarms within %d minutes", flood_raised, flood_minutes);   // (the plant's, not the project's)
        record_flood("flood", flood_raised);
        if(!flood_timer)
            flood_timer = lv_timer_create([](lv_timer_t* t) {
                Impl* mp = static_cast<Impl*>(lv_timer_get_user_data(t));
                mp->prune();
                // over when the window holds less than half (it does not go on and off at the limit)
                if(static_cast<int>(mp->raises.size()) * 2 >= mp->flood_count) return;
                mp->flood = false;
                HML_INFO("alarms: the alarm flood is over (%d alarms)", mp->flood_raised);
                mp->record_flood("flood_end", mp->flood_raised);
                mp->flood_timer = nullptr;
                lv_timer_delete(t);
                mp->changed();
            }, 1000, this);
    }

    // The state at the end of the last run, from the rows that decide it - however many others follow them. (It was
    // read from the 16 newest rows of the alarm: an alarm that waited for its acknowledgement while its condition came
    // and went under a suppression - a "suppressed" row each time - was no alarm any more after a restart, and a
    // shelving was forgotten the same way: review 5 FR6.)
    void restore(Alarm& a)
    {
        a.active = false; a.acked = true;
        a.shelved = false; a.shelved_until = 0; a.shelved_by.clear(); a.shelve_reason.clear();
        // the newest shelving or its end
        for(const LogRow& r : db.query("name = ?1 AND event IN ('shelved', 'unshelved')", { a.name }, 1, true)) {
            const AlarmEvent e = to_event(r);
            if(e.event != "shelved") break;
            const int64_t until = std::atoll(e.value.c_str());
            if(until > now() && a.shelvable) {
                a.shelved = true; a.shelved_until = until; a.shelved_by = e.user;
                const size_t sp = e.value.find(' ');
                if(sp != std::string::npos) a.shelve_reason = e.value.substr(sp + 1);
                // how long it was shelved for (the row's own time to its end); what makes no sense - a clock
                // that jumped - is the longest shelving there is
                const int64_t len = until - e.ts_ms;
                a.shelve_ms = len >= 60000 && len <= kMaxShelveMs ? len : kMaxShelveMs;
                cap_shelving(a);
            }
        }
        // The newest raise, and the clear and the acknowledgement that came after it. One query finds them as a rule
        // (after a raise there is one "cleared" and one "acked" at most); when it does not reach the raise, each is asked for.
        constexpr int kLook = 8;
        std::vector<LogRow> rows = db.query("name = ?1 AND event IN ('raised', 'cleared', 'acked')", { a.name }, kLook, true);
        const bool reached = std::any_of(rows.begin(), rows.end(), [](const LogRow& r) { return r.size() > 3 && r[3].s == "raised"; });
        if(!reached && static_cast<int>(rows.size()) == kLook) {
            rows = db.query("name = ?1 AND event = 'raised'", { a.name }, 1, true);
            if(!rows.empty()) {
                const int64_t raise_id = rows[0][0].i;
                std::vector<LogRow> after = db.query("name = ?1 AND event = 'cleared' AND id > ?2", { a.name, raise_id }, 1, true);
                for(LogRow& r : db.query("name = ?1 AND event = 'acked' AND id > ?2", { a.name, raise_id }, 1, true)) after.push_back(std::move(r));
                after.push_back(std::move(rows[0]));
                rows = std::move(after);
            }
        }
        bool cleared = false, acked = false;
        for(const LogRow& r : rows) {
            AlarmEvent e = to_event(r);
            if(e.event == "cleared") { if(!cleared) { cleared = true; a.cleared_ms = e.ts_ms; } }
            else if(e.event == "acked") { if(!acked) { acked = true; a.acked_ms = e.ts_ms; a.acked_by = e.user; } }
            else if(e.event == "raised") {
                a.active = !cleared;
                a.acked = acked || !a.need_ack;
                a.raised_ms = e.ts_ms;
                a.value = e.value;
                return;
            }
        }
        a.cleared_ms = a.acked_ms = 0; a.acked_by.clear();      // no raise found: nothing pending
    }

    // load(): bring the restored state up to date with the tags without recording what is unchanged
    // An alarm that was active (and maybe acknowledged) at the last stop is not cleared by the tag's
    // initial value: the driver, the simulation or a script has not written the tag yet. It used to
    // clear at once and be raised again a moment later - unacknowledged, with a false cleared / raised
    // pair in the log on every start. It is kept until a value comes, or for kHoldMs at most.
    static constexpr uint32_t kHoldMs = 10000;
    void start(Alarm& a)
    {
        // read from a PLC that has not answered yet: as it was at the last stop until it does (an active alarm was
        // recorded "cleared" 10 s after a start with the PLC away; an alarm true on the initial value was "raised")
        if(waiting(a)) { a.held = true; a.waited = !device_read(a); return; }
        const bool now = a.evaluate() && !a.blocked();
        if(now == a.active) return;
        if(a.active && !now) { a.held = true; return; }
        // A tag that no driver reads - a script's, a schedule's - holds its initial value until the project writes it, a
        // moment after the start: the alarm was raised on it and cleared at once, an unacknowledged pair on every start.
        // It waits kSettleMs for a value; still true then, it is raised.
        if(!device_read(a)) { a.held = true; a.settling = true; return; }
        update(a);
    }
    static constexpr uint32_t kSettleMs = 1500;

    // The hold timer: looks at the held alarms until none is (started by load)
    void watch_held()
    {
        if(hold_timer || std::none_of(items.begin(), items.end(), [](const auto& a) { return a->held; })) return;
        hold_timer = lv_timer_create([](lv_timer_t* t) {
            Impl* mp = static_cast<Impl*>(lv_timer_get_user_data(t));
            bool still = false;
            Impl::Batch all_at_once(*mp);
            for(auto& a : mp->items) {
                if(!a->held) continue;
                if(Impl::waiting(*a)) { still = true; continue; }                  // the PLC: as long as it takes
                // a value came from the PLC (also one equal to the initial value: no change was told), the tags it waited
                // for came (a script's result, "from": #718), or, for a tag that no driver reads, kHoldMs passed without
                // a value: what the tag says now
                if(a->waited || Impl::device_read(*a) || lv_tick_elaps(mp->hold_since) >= (a->settling ? Impl::kSettleMs : Impl::kHoldMs)) { a->settling = false; mp->update(*a); }
                else still = true;
            }
            if(!still) { mp->hold_timer = nullptr; lv_timer_delete(t); }
        }, 250, this);
    }

    // A shelving never ends later than its own length from now. With the clock set back (a dead battery and then
    // NTP, a hand in the settings, a restore on another day) "until" lay as far ahead as the clock went back: an
    // alarm shelved for 30 minutes stayed away for a year, and nobody saw it. Looked at when the state is read back
    // and at every check of the timer; the new end is recorded (it holds over the next restart) and said in the log.
    static constexpr int64_t kMaxShelveMs = 1440LL * 60000;
    void cap_shelving(Alarm& a)
    {
        if(!a.shelved) return;
        const int64_t len = a.shelve_ms > 0 && a.shelve_ms <= kMaxShelveMs ? a.shelve_ms : kMaxShelveMs;
        const int64_t most = now() + len;
        if(a.shelved_until <= most + 1000) return;               // (the same moment, read twice)
        HML_WARN("alarm '%s': shelved until %s, more than the %lld min it was shelved for from now (the clock was set back?) - it ends at %s",
                 a.name.c_str(), LogDb::format_time(a.shelved_until).c_str(), static_cast<long long>(len / 60000), LogDb::format_time(most).c_str());
        a.shelved_until = most;
        record_value(a, now(), "shelved", std::to_string(most) + (a.shelve_reason.empty() ? "" : " " + a.shelve_reason), a.shelved_by);
        gen++;
    }
    void unshelve(Alarm& a, const std::string& user)
    {
        a.shelved = false;
        a.shelved_until = 0;
        record_value(a, now(), "unshelved", "", user);
        a.shelved_by.clear();
        a.shelve_reason.clear();
        a.hit = false;
        if(!a.held) update(a);                  // the condition holds: a new alarm, to acknowledge
        changed();
    }
    // a timer while something is shelved: its time is up -> back
    void watch_shelving()
    {
        const bool any = std::any_of(items.begin(), items.end(), [](const auto& a) { return a->shelved; });
        if(any && !shelve_timer)
            shelve_timer = lv_timer_create([](lv_timer_t* t) {
                Impl* mp = static_cast<Impl*>(lv_timer_get_user_data(t));
                for(auto& a : mp->items) mp->cap_shelving(*a);
                const int64_t now = mp->now();
                for(auto& a : mp->items) if(a->shelved && now >= a->shelved_until) mp->unshelve(*a, "");
                if(std::none_of(mp->items.begin(), mp->items.end(), [](const auto& a) { return a->shelved; })) {
                    mp->shelve_timer = nullptr;
                    lv_timer_delete(t);
                }
            }, 1000, this);
    }
};

Alarms::Alarms() : impl_(std::make_unique<Impl>()) {}
Alarms::~Alarms() = default;

void Alarms::clear()
{
    Impl& m = *impl_;
    tags().unsubscribe_group(SubGroup::Alarm);          // (with the hook at the end of a pass)
    if(m.hold_timer) { lv_timer_delete(m.hold_timer); m.hold_timer = nullptr; }
    if(m.delay_timer) { lv_timer_delete(m.delay_timer); m.delay_timer = nullptr; }
    if(m.shelve_timer) { lv_timer_delete(m.shelve_timer); m.shelve_timer = nullptr; }
    if(m.flood_timer) { lv_timer_delete(m.flood_timer); m.flood_timer = nullptr; }
    m.raises.clear();
    m.flood = false;
    m.flood_raised = 0;
    m.flood_count = kAlarmFloodCount;
    m.flood_minutes = kAlarmFloodMinutes;
    m.items.clear();
    m.first_out_witness.clear();
    m.batch = 0;
    m.in_pass = m.stale = false;
    m.shelve_level = 0;
    m.shelve_minutes = alarm_default_shelve_minutes();
    m.shelve_reasons.clear();
    m.unchecked = 0;
    m.away_said = false;
    m.old_said = false;
    m.db.close();
    m.runs.close();
    m.ack_level = 0;
    m.gen++;
}

bool driver_type_has_link(const std::string& type)
{
    return plc_driver_type(type) || iequals(type, "mqtt");
}

json comm_alarm_items(const json* drivers)
{
    json out = json::array();
    if(!drivers || !drivers->is_array()) return out;
    const std::vector<std::string> names = driver_run_names(drivers);
    for(size_t i = 0; i < drivers->size(); i++) {
        const json& d = (*drivers)[i];
        if(!d.is_object() || !jbool(d, "enabled", true)) continue;
        const std::string type = jstr(d, "type", "");
        if(!driver_type_has_link(type)) continue;
        const std::string& name = names[i];
        const json* ca = jget(d, "comm_alarm");
        if(ca && ca->is_boolean() && !ca->get<bool>()) continue;
        json item{ { "name", "comm." + name }, { "tag", kCommLostTagPrefix + name }, { "message", sys_text("No connection") + ": " + name },
                   { "severity", "critical" }, { "delay_ms", kCommAlarmDelayMs }, { "clear_delay_ms", kCommAlarmDelayMs } };
        if(ca && ca->is_object())
            for(const char* k : { "severity", "message", "delay_ms", "clear_delay_ms", "ack", "shelvable", "equipment", "first_out", "procedure" })
                if(const json* v = jget(*ca, k)) item[k] = *v;
        out.push_back(std::move(item));
    }
    return out;
}

int Alarms::load(const json* section, const std::string& base_dir, bool read_only, const json* drivers, const std::vector<HeldFeedback>* held)
{
    Impl& m = *impl_;
    clear();
    m.base_dir = base_dir;
    LogDbConfig cfg = parse_log_config(section, base_dir, "logs/alarm.db", 100000);
    // (events, not samples: written every second unless commit_s says otherwise - a kill lost 5 s of alarms and acks)
    if(!section || !section->is_object() || !jget(*section, "commit_s")) cfg.commit_s = 1;
    if(read_only) { if(section && section->is_object() && m.db.open(cfg, true)) { m.runs.open(cfg, true); return 1; } return 0; }
    m.changed();                                // the sys.alarm.* tags exist even without alarms
    if(!section || !section->is_object()) return 0;
    // (no history - a locked or unusable file - must not mean no alarms: they are watched all the same, and the
    // log says why nothing is recorded; a damaged file was already set aside and a new one started by LogDb).
    // "enabled": false is "record" switched off in the designer: no history, but the alarms are watched and shown
    // all the same - it switched the alarms off altogether, with no word about it.
    if(!cfg.enabled) HML_INFO("alarms: not recorded (\"enabled\": false); the alarms are watched and shown all the same");
    else if(!m.db.open(cfg)) HML_ERROR("alarms: the alarm history cannot be recorded ('%s'); the alarms are watched and shown all the same", cfg.path.c_str());
    else m.runs.open(cfg, false);
    m.ack_level = std::max(0, static_cast<int>(jnum(*section, "ack_level", 0)));
    m.shelve_level = std::max(0, static_cast<int>(jnum(*section, "shelve_level", m.ack_level)));
    if(const json* sm = jget(*section, "shelve_minutes"); sm && sm->is_array()) {
        m.shelve_minutes.clear();
        for(const json& v : *sm) if(v.is_number()) { const int n = static_cast<int>(v.get<double>()); if(n >= 1 && n <= 1440) m.shelve_minutes.push_back(n); }
        if(m.shelve_minutes.empty()) m.shelve_minutes = alarm_default_shelve_minutes();
    }
    m.flood_count = std::clamp(static_cast<int>(jnum(*section, "flood_count", kAlarmFloodCount)), 0, 10000);
    m.flood_minutes = std::clamp(static_cast<int>(jnum(*section, "flood_minutes", kAlarmFloodMinutes)), 1, 1440);
    if(const json* sr = jget(*section, "shelve_reasons"); sr && sr->is_array())
        for(const json& v : *sr) if(v.is_string() && !v.get<std::string>().empty()) m.shelve_reasons.push_back(v.get<std::string>());

    const json* list = jget(*section, "items");
    // the project's items, then the "No connection" alarms of the drivers (alarm.hpp) - on tags that are made here
    // (comm_watch keeps them); an item of the project with such a name is the project's own and stays
    std::vector<json> all;
    if(list && list->is_array()) for(const json& aj : *list) all.push_back(aj);
    const size_t own = all.size();
    for(json& c : comm_alarm_items(drivers)) {
        if(!tags().find(jstr(c, "tag", ""))) { const Value off = Value::number(0, TagType::Bool); tags().create(jstr(c, "tag", ""), TagType::Bool, &off, false, 0, 0); }
        all.push_back(std::move(c));
    }
    // ... and the alarms of the held buttons (held_feedback.hpp) - on the project's own tags
    const size_t held_from = all.size();
    if(held) for(json& h : held_feedback_alarm_items(*held)) all.push_back(std::move(h));
    {
        std::set<std::string> names;
        for(size_t ai = 0; ai < all.size(); ai++) {
            const json& aj = all[ai];
            auto a = std::make_unique<Alarm>();
            a->name = jstr(aj, "name", "");
            if(a->name.empty()) { HML_WARN("alarm without \"name\" skipped"); continue; }
            const bool dup = !names.insert(a->name).second;         // (a walk through all alarms for each one: 0.5 s at 10 000)
            if(dup && ai >= own) continue;                       // (the project has an alarm of that name)
            if(dup) { HML_WARN("alarm '%s' defined twice, keeping the first", a->name.c_str()); continue; }
            if(!jbool(aj, "enabled", true)) continue;
            std::string tn = jstr(aj, "tag", "");
            a->tag = tags().find(tn);
            if(!a->tag) { HML_WARN("alarm '%s': unknown tag '%s'", a->name.c_str(), tn.c_str()); continue; }
            std::string cond = jstr(aj, "condition", "true");
            if(!parse_cond(cond, a->cond)) { HML_WARN("alarm '%s': unknown condition '%s' (true | false | eq | ne | gt | lt | ge | le)", a->name.c_str(), cond.c_str()); continue; }
            if(auto vt = jstr_opt(aj, "value_tag"); vt && !vt->empty()) {
                a->value_tag = tags().find(*vt);
                if(!a->value_tag) { HML_WARN("alarm '%s': unknown value_tag '%s'", a->name.c_str(), vt->c_str()); continue; }
            }
            else if(const json* v = jget(aj, "value")) {
                if(v->is_string()) { a->value_is_str = true; a->value_str = v->get<std::string>(); a->value_num = text_number(a->value_str, a->tag); }
                else a->value_num = jscalar_to_number(*v);
            }
            a->message = jstr(aj, "message", a->name);
            a->severity = jstr(aj, "severity", "warning");
            a->equipment = jstr(aj, "equipment", "");
            a->need_ack = jbool(aj, "ack", true);
            a->delay_ms = static_cast<uint32_t>(std::clamp(jnum(aj, "delay_ms", 0), 0.0, 3600000.0));
            a->clear_delay_ms = static_cast<uint32_t>(std::clamp(jnum(aj, "clear_delay_ms", 0), 0.0, 3600000.0));
            a->deadband = std::max(0.0, jnum(aj, "deadband", 0));
            // (a critical alarm - a fire, an emergency stop - is not kept away for hours by a long press, unless its item says so)
            a->shelvable = jbool(aj, "shelvable", !iequals(a->severity, "critical"));
            a->first_out_group = jstr(aj, "first_out", "");
            if(const json* p = jget(aj, "procedure")) {
                // { "steps": [ { "text", "image" } | "text", ... ], "contact": "..." }
                const json* st = p->is_object() ? jget(*p, "steps") : nullptr;
                if(!st || !st->is_array()) HML_WARN("alarm '%s': procedure needs \"steps\" (a list of { \"text\", \"image\" })", a->name.c_str());
                else for(const json& s : *st) {
                    AlarmProcedureStep step;
                    if(s.is_string()) step.text = s.get<std::string>();
                    else if(s.is_object()) { step.text = jstr(s, "text", ""); step.image = jstr(s, "image", ""); }
                    if(step.text.empty() && step.image.empty()) continue;
                    if(a->steps.size() >= kAlarmProcedureMaxSteps) { HML_WARN("alarm '%s': procedure: more than %d steps, the rest left out", a->name.c_str(), static_cast<int>(kAlarmProcedureMaxSteps)); break; }
                    a->steps.push_back(std::move(step));
                }
                if(p->is_object()) a->contact = jstr(*p, "contact", "");
            }
            if(auto st = jstr_opt(aj, "suppress_tag"); st && !st->empty()) {
                a->sup_tag = tags().find(*st);
                if(!a->sup_tag) HML_WARN("alarm '%s': unknown suppress_tag '%s' (never suppressed)", a->name.c_str(), st->c_str());
                const std::string sc = jstr(aj, "suppress_condition", "true");
                if(a->sup_tag && !parse_cond(sc, a->sup_cond)) { HML_WARN("alarm '%s': unknown suppress_condition '%s' (never suppressed)", a->name.c_str(), sc.c_str()); a->sup_tag = nullptr; }
                if(const json* v = jget(aj, "suppress_value")) {
                    if(v->is_string()) { a->sup_is_str = true; a->sup_str = v->get<std::string>(); a->sup_num = text_number(a->sup_str, a->sup_tag); }
                    else a->sup_num = jscalar_to_number(*v);
                }
            }

            a->held_watch = ai >= held_from;
            Alarm* raw = a.get();
            Impl* mp = &m;
            // (in_pass: the sys.alarm.* tags are set once, at the end of this pass of the tags - pass_end())
            auto on_tag = [mp, raw](Tag&, const Value&, const void*) { mp->in_pass = true; mp->update(*raw); };
            a->tag->subscribe(SubGroup::Alarm, on_tag);
            if(a->value_tag) a->value_tag->subscribe(SubGroup::Alarm, on_tag);
            if(a->sup_tag && a->sup_tag != a->tag && a->sup_tag != a->value_tag) a->sup_tag->subscribe(SubGroup::Alarm, on_tag);
            m.items.push_back(std::move(a));
        }
    }
    tags().on_pass_end(SubGroup::Alarm, [mp = &m] { mp->pass_end(); });
    {
        Impl::Batch all_at_once(m);
        for(auto& a : m.items) m.restore(*a);
        for(auto& a : m.items) m.start(*a);
    }
    m.watch_shelving();
    if(std::any_of(m.items.begin(), m.items.end(), [](const auto& a) { return a->delay_ms > 0 || a->clear_delay_ms > 0 || a->held_watch; }))
        m.delay_timer = lv_timer_create([](lv_timer_t* t) {
            Impl* mp = static_cast<Impl*>(lv_timer_get_user_data(t));
            Impl::Batch all_at_once(*mp);
            mp->watch_links();
            for(auto& a : mp->items) if(a->pending && !a->held) mp->update(*a);
        }, 200, &m);
    m.hold_since = lv_tick_get();
    m.watch_held();
    m.changed();
    // (review 3 SAF-10: "recording to alarm.db" right after "not recorded")
    if(m.db.is_open()) HML_INFO("alarms: %d defined, recording to '%s'", static_cast<int>(m.items.size()), cfg.path.c_str());
    else HML_INFO("alarms: %d defined, watched and shown, not recorded", static_cast<int>(m.items.size()));
    return static_cast<int>(m.items.size());
}

bool Alarms::enabled() const { return impl_->db.is_open(); }
size_t Alarms::count() const { return impl_->items.size(); }
LogDb& Alarms::db() { return impl_->db; }
std::vector<std::pair<int64_t, int64_t>> Alarms::off_periods(int64_t from_ms, int64_t to_ms) { return impl_->runs.off(from_ms, to_ms); }
uint64_t Alarms::generation() const { return impl_->gen; }
uint64_t Alarms::counted() const { return impl_->counted; }
int Alarms::ack_level() const { return impl_->ack_level; }

bool Alarms::active(const std::string& name) const
{
    for(const auto& a : impl_->items) if(a->name == name) return a->active;
    return false;
}

std::vector<std::string> Alarms::active_names() const
{
    std::vector<std::string> out;
    for(const auto& a : impl_->items) if(a->active) out.push_back(a->name);
    return out;
}

std::vector<AlarmStatus> Alarms::current() const
{
    std::vector<AlarmStatus> out;
    for(const auto& a : impl_->items) if(a->current() || a->shelved) out.push_back(a->status());
    std::stable_sort(out.begin(), out.end(), [](const AlarmStatus& x, const AlarmStatus& y) {
        return x.raised_ms != y.raised_ms ? x.raised_ms > y.raised_ms : x.seq > y.seq;
    });
    return out;
}

std::optional<AlarmProcedure> Alarms::procedure(const std::string& name) const
{
    for(const auto& a : impl_->items) {
        if(a->name != name) continue;
        if(a->steps.empty()) return std::nullopt;
        AlarmProcedure p;
        for(const AlarmProcedureStep& s : a->steps) p.steps.push_back({ s.text.empty() ? "" : texts().resolve(s.text), s.image });
        p.contact = a->contact.empty() ? "" : texts().resolve(a->contact);
        return p;
    }
    return std::nullopt;
}
const std::string& Alarms::base_dir() const { return impl_->base_dir; }

std::optional<AlarmStatus> Alarms::status(const std::string& name) const
{
    for(const auto& a : impl_->items) if(a->name == name) return a->status();
    return std::nullopt;
}

void Alarms::set_listener(std::function<void(const AlarmEvent&)> fn) { impl_->listener = std::move(fn); }
size_t Alarms::active_count() const { size_t n = 0; for(const auto& a : impl_->items) n += a->active ? 1 : 0; return n; }
size_t Alarms::unacked_count() const { size_t n = 0; for(const auto& a : impl_->items) n += a->acked ? 0 : 1; return n; }

std::vector<std::string> Alarms::severities() const
{
    std::vector<std::string> out;
    for(const auto& a : impl_->items) if(std::find(out.begin(), out.end(), a->severity) == out.end()) out.push_back(a->severity);
    return out;
}

std::string Alarms::equipment_of(const std::string& name) const
{
    for(const auto& a : impl_->items) if(a->name == name) return a->equipment.empty() ? "" : texts().resolve(a->equipment);
    return "";
}

bool Alarms::ack(const std::string& name, const std::string& user)
{
    Impl& m = *impl_;
    for(auto& a : m.items) {
        if(a->name != name) continue;
        if(a->acked) return false;
        a->acked = true;
        a->acked_ms = m.now();
        a->acked_by = user;
        m.record(*a, a->acked_ms, "acked", user);
        m.changed();
        return true;
    }
    return false;
}

int Alarms::ack_all(const std::string& user)
{
    // One walk, and the sys.alarm.* tags counted once after it. It went through ack() for each name - a search through
    // all alarms and a count of all alarms for every one of them: 10 000 unacknowledged alarms (a flood) held the HMI
    // still for 2.1 s at the touch of "acknowledge all" (review 5, Q5). The rows of the log are queued and written
    // by the log's own thread in one transaction (logdb.cpp).
    Impl& m = *impl_;
    Impl::Batch all_at_once(m);
    const int64_t ts = m.now();
    int n = 0;
    for(auto& a : m.items) {
        if(a->acked) continue;
        a->acked = true;
        a->acked_ms = ts;
        a->acked_by = user;
        m.record(*a, ts, "acked", user);
        n++;
    }
    if(n) m.changed();
    return n;
}

bool Alarms::shelve(const std::string& name, int minutes, const std::string& user, const std::string& reason)
{
    Impl& m = *impl_;
    if(minutes < 1 || minutes > 1440) return false;
    if(!m.shelve_reasons.empty() && std::find(m.shelve_reasons.begin(), m.shelve_reasons.end(), reason) == m.shelve_reasons.end()) return false;
    for(auto& a : m.items) {
        if(a->name != name) continue;
        if(!a->shelvable || a->shelved) return false;
        const int64_t ts = m.now();
        // the operator has seen it: it is acknowledged by who shelves it
        if(!a->acked) {
            a->acked = true; a->acked_ms = ts; a->acked_by = user;
            m.record(*a, ts, "acked", user);
        }
        a->shelved = true;
        a->shelve_ms = static_cast<int64_t>(minutes) * 60000;
        a->shelved_until = m.now() + a->shelve_ms;
        a->shelved_by = user;
        a->shelve_reason = reason;
        m.record_value(*a, ts, "shelved", std::to_string(a->shelved_until) + (reason.empty() ? "" : " " + reason), user);
        if(!a->held) m.update(*a);              // an active one is cleared now
        m.changed();
        m.watch_shelving();
        return true;
    }
    return false;
}

bool Alarms::unshelve(const std::string& name, const std::string& user)
{
    Impl& m = *impl_;
    for(auto& a : m.items) {
        if(a->name != name) continue;
        if(!a->shelved) return false;
        m.unshelve(*a, user);
        return true;
    }
    return false;
}

std::set<std::string> Alarms::message_names() const
{
    std::set<std::string> out;
    for(const auto& a : impl_->items) if(!a->need_ack) out.insert(a->name);
    return out;
}
bool Alarms::flood() const { return impl_->flood; }
int Alarms::flood_count() const { return impl_->flood_count; }
int Alarms::flood_minutes() const { return impl_->flood_minutes; }
int Alarms::severity_rank(const std::string& s)
{
    if(iequals(s, "critical")) return 4;
    if(iequals(s, "error") || iequals(s, "alarm")) return 3;
    if(iequals(s, "info")) return 1;
    return 2;                                               // warning, and a name of the project's own
}

void Alarms::set_clock(std::function<int64_t()> now_ms) { impl_->clock = std::move(now_ms); }
int64_t Alarms::now_ms() const { return impl_->now(); }

// The tag's device (the driver whose connection is away)
// The tag's device (the driver whose connection is away) - of a tag it is made from ("from", #718) for one that has none
static std::string away_name(const Tag& t, int depth = 0)
{
    if(std::string d = t.device_driver(); !d.empty()) return d;
    if(depth < 8) for(const Tag* s : t.sources()) if(std::string d = away_name(*s, depth + 1); !d.empty()) return d;
    return std::string();
}

size_t Alarms::watch_unchecked(const std::function<bool(const Tag&)>& no_value, const std::function<bool(const Tag&)>& away,
                               const std::function<bool(const Tag&)>& old)
{
    Impl& m = *impl_;
    Impl::Batch all_at_once(m);
    size_t n = 0, n_away = 0, n_old = 0;
    std::string away_of, old_of;
    // every tag an alarm reads: the one it watches, the one it compares with, the one that suppresses it
    auto first = [](const Alarm& a, const std::function<bool(const Tag&)>& is) -> const Tag* {
        if(!is) return nullptr;
        for(const Tag* t : { static_cast<const Tag*>(a.tag), static_cast<const Tag*>(a.value_tag), static_cast<const Tag*>(a.sup_tag) }) if(t && is(*t)) return t;
        return nullptr;
    };
    for(auto& a : m.items) {
        // held while its tags waited, after the hold timer of the start (a script wrote its tag from initial values,
        // #718): looked at once they do not
        if(a->held && a->waited && !Impl::waiting(*a)) m.update(*a);
        const Tag* none = first(*a, no_value);
        const Tag* gone = none ? nullptr : first(*a, away);
        const Tag* aged = none || gone ? nullptr : first(*a, old);
        if(none) {
            n++;
            if(!a->unchecked_said) HML_ERROR("alarm '%s' is NOT CHECKED: the device gives no value for its tag '%s'", a->name.c_str(), none->name().c_str());
        }
        else if(a->unchecked_said) HML_INFO("alarm '%s' is checked again", a->name.c_str());
        a->unchecked_said = none != nullptr;
        if(gone) {
            n++;
            if(n_away++ == 0) away_of = away_name(*gone);
        }
        if(aged) {
            n++;
            if(n_old++ == 0) old_of = away_name(*aged);
        }
        // held button: neither raised nor cleared while its tag has no value; looked at again when one comes
        if(a->held_watch && (none != nullptr || gone != nullptr || aged != nullptr) != a->no_value) {
            a->no_value = !a->no_value;
            m.update(*a);
        }
        // a suppress tag without a value does not suppress: the alarm is looked at again when that changes
        const bool missing = a->sup_tag && ((no_value && no_value(*a->sup_tag)) || (away && away(*a->sup_tag)) || (old && old(*a->sup_tag)));
        if(missing != a->sup_missing) {
            a->sup_missing = missing;
            if(missing) HML_WARN("alarm '%s': its suppress_tag '%s' has no value (the device is away, or gives none): the alarm is not suppressed until it has one",
                                 a->name.c_str(), a->sup_tag->name().c_str());
            m.update(*a);
        }
    }
    // (one line for a connection that went, not one for each alarm - the driver has said that it is away)
    if(n_away && !m.away_said) HML_ERROR("%d alarm(s) are NOT CHECKED: no connection to the device of their tags ('%s')", static_cast<int>(n_away), away_of.c_str());
    else if(!n_away && m.away_said) HML_INFO("the alarms of the device(s) that were away are checked again");
    m.away_said = n_away > 0;
    if(n_old && !m.old_said) HML_ERROR("%d alarm(s) are NOT CHECKED: the values of the device of their tags are old - not read for a while ('%s')", static_cast<int>(n_old), old_of.c_str());
    else if(!n_old && m.old_said) HML_INFO("the alarms of the device(s) whose values were old are checked again");
    m.old_said = n_old > 0;
    if(n != m.unchecked) { m.unchecked = n; m.changed(); }
    return n;
}
size_t Alarms::unchecked_count() const { return impl_->unchecked; }

void Alarms::set_held(const std::string& tag, bool held)
{
    Impl& m = *impl_;
    Impl::Batch all_at_once(m);
    for(auto& a : m.items) {
        if(!a->held_watch || a->pressed == held || a->tag->name() != tag) continue;
        a->pressed = held;
        if(!a->held) m.update(*a);              // (still as at the last stop until its tag has a value: start)
    }
}
size_t Alarms::shelved_count() const { size_t n = 0; for(const auto& a : impl_->items) n += a->shelved ? 1 : 0; return n; }
int Alarms::shelve_level() const { return impl_->shelve_level; }
const std::vector<int>& Alarms::shelve_minutes() const { return impl_->shelve_minutes; }
const std::vector<std::string>& Alarms::shelve_reasons() const { return impl_->shelve_reasons; }

std::vector<AlarmEvent> Alarms::query(int limit, bool newest_first)
{
    std::vector<AlarmEvent> out;
    for(const LogRow& r : impl_->db.query("", {}, limit, newest_first)) out.push_back(to_event(r));
    return out;
}

namespace {
// the WHERE of a history query; values go in as parameters
std::string history_where(const std::string& severity, int64_t since_ms, LogRow& binds)
{
    std::string where;
    if(!severity.empty()) { binds.emplace_back(severity); where = "severity = ?" + std::to_string(binds.size()); }
    if(since_ms > 0) { binds.emplace_back(since_ms); where += (where.empty() ? "" : " AND ") + std::string("ts >= ?") + std::to_string(binds.size()); }
    return where;
}
} // namespace

std::vector<AlarmEvent> Alarms::history(int limit, int offset, const std::string& severity, int64_t since_ms)
{
    std::vector<AlarmEvent> out;
    if(limit <= 0) return out;
    LogRow binds;
    std::string where = history_where(severity, since_ms, binds);
    for(const LogRow& r : impl_->db.query(where, binds, limit, true, std::max(0, offset))) out.push_back(to_event(r));
    return out;
}

int64_t Alarms::history_count(const std::string& severity, int64_t since_ms)
{
    LogRow binds;
    std::string where = history_where(severity, since_ms, binds);
    return impl_->db.count(where, binds);
}

LogExport Alarms::export_job(std::string path)
{
    if(path.empty() && impl_->db.is_open()) path = impl_->db.export_path("alarm-log");
    return impl_->db.export_job(path, { "time", "name", "event", "severity", "message", "value", "user", "utc_offset" }, [](const LogRow& r, std::vector<std::string>& cells) {
        const AlarmEvent e = to_event(r);
        cells = { LogDb::format_time(e.ts_ms), e.name, e.event, e.severity, e.message, e.value, e.user, LogDb::utc_offset(e.ts_ms) };
    });
}

int64_t Alarms::export_csv(std::string path)
{
    if(!impl_->db.is_open()) { HML_ERROR("alarm log: export failed: no alarms are defined"); return -1; }
    std::string why;
    const int64_t n = export_job(std::move(path))(nullptr, &why);
    if(n < 0) HML_ERROR("alarm log: export failed: %s", why.c_str());
    return n;
}

Alarms& alarms()
{
    static Alarms instance;
    return instance;
}

std::string alarm_text_line(const std::string& s, size_t max_bytes)
{
    std::string out;
    out.reserve(std::min(s.size(), max_bytes));
    for(unsigned char c : s) out.push_back(c < 0x20 || c == 0x7f ? ' ' : static_cast<char>(c));
    if(out.size() <= max_bytes) return out;
    size_t cut = max_bytes;
    while(cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) cut--;     // not inside a UTF-8 character
    return out.substr(0, cut) + "\xE2\x80\xA6";
}

} // namespace hml
