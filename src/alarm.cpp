#include "alarm.hpp"
#include <cmath>
#include <algorithm>
#include <set>
#include <cstdlib>
#include <tuple>
#include "tag.hpp"
#include "texts.hpp"
#include "util.hpp"
#include "lvgl.h"
#include "run_log.hpp"

namespace hml {
namespace {

enum class Cond { True, False, Eq, Ne, Gt, Lt, Ge, Le };

struct Alarm {
    std::string name, message, severity, equipment;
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

    // state
    bool        active = false;
    bool        acked = true;
    int64_t     raised_ms = 0, cleared_ms = 0, acked_ms = 0;
    uint64_t    seq = 0;                    // order of the raises (several can share a millisecond)
    std::string acked_by, value;
    bool        held = false;               // active at the last stop, not by the tag's first value: kept (see start)
    bool        settling = false;           // raised by the initial value of a tag no driver reads: waits kSettleMs (start)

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

    AlarmStatus status() const
    {
        AlarmStatus s;
        s.name = name; s.message = texts().resolve(message); s.severity = severity; s.value = value; s.acked_by = acked_by;
        s.equipment = equipment.empty() ? "" : texts().resolve(equipment);
        s.active = active; s.acked = acked; s.need_ack = need_ack;
        s.raised_ms = raised_ms; s.cleared_ms = cleared_ms; s.acked_ms = acked_ms; s.seq = seq;
        return s;
    }
};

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
    uint64_t gen = 1;
    uint64_t seq = 0;
    int      ack_level = 0;
    lv_timer_t* hold_timer = nullptr;
    lv_timer_t* delay_timer = nullptr;          // looks at the alarms whose change waits for a delay
    uint32_t    hold_since = 0;
    // read from a PLC (it has answered by now: no need to wait for kHoldMs)
    static bool device_read(const Alarm& a) { return a.tag->device_fed() || (a.value_tag && a.value_tag->device_fed()); }
    RunLog runs;                             // when it was running (the statistics leave the rest out)

    std::function<void(const AlarmEvent&)> listener;

    void record(Alarm& a, int64_t ts, const char* event, const std::string& user = "")
    {
        const std::string message = texts().resolve(a.message);
        db.add(ts, { a.name, event, a.severity, message, a.value, user });
        if(listener) {
            AlarmEvent e;
            e.ts_ms = ts; e.name = a.name; e.event = event; e.severity = a.severity; e.message = message; e.value = a.value; e.user = user;
            listener(e);
        }
    }

    void changed()
    {
        gen++;
        size_t active = 0, unacked = 0;
        const Alarm* latest = nullptr;           // newest unacknowledged, else newest active
        for(const auto& a : items) {
            if(a->active) active++;
            if(!a->acked) unacked++;
            if(!a->current()) continue;
            auto rank = [](const Alarm* x) { return std::make_tuple(!x->acked ? 1 : 0, x->raised_ms, x->seq); };
            if(!latest || rank(a.get()) > rank(latest)) latest = a.get();
        }
        set_sys_tag("sys.alarm.active", TagType::Int, Value::number(static_cast<double>(active), TagType::Int));
        set_sys_tag("sys.alarm.unacked", TagType::Int, Value::number(static_cast<double>(unacked), TagType::Int));
        set_sys_tag("sys.alarm.latest", TagType::String, Value::string(latest ? texts().resolve(latest->message) : ""));
        set_sys_tag("sys.alarm.latest_severity", TagType::String, Value::string(latest ? latest->severity : ""));
    }

    // the tags of the alarm still hold their initial values: the PLC has not answered since the start
    static bool waiting(const Alarm& a) { return a.tag->waiting_for_device() || (a.value_tag && a.value_tag->waiting_for_device()); }

    void update(Alarm& a)
    {
        if(waiting(a)) { a.held = true; return; }   // (a write of the HMI side, an initial value: not the machine's)
        a.held = false;                         // (a value came: the alarm follows it from now on)
        a.settling = false;
        if(a.not_a_number()) {
            a.pending = false;
            if(!a.nan_said) HML_WARN("alarm '%s': the value of '%s' is not a number: the alarm keeps its state until a number comes", a.name.c_str(), a.tag->name().c_str());
            a.nan_said = true;
            return;
        }
        a.nan_said = false;
        bool now = a.evaluate();
        if(now == a.active) { a.pending = false; return; }
        if(const uint32_t d = now ? a.delay_ms : a.clear_delay_ms; d > 0) {
            if(!a.pending || a.pending_to != now) { a.pending = true; a.pending_to = now; a.pending_since = lv_tick_get(); }
            if(lv_tick_elaps(a.pending_since) < d) return;          // (the delay timer looks again)
        }
        a.pending = false;
        const int64_t ts = LogDb::now_ms();
        a.active = now;
        a.value = a.tag->get().format();
        if(now) {
            a.raised_ms = ts;
            a.seq = ++seq;
            a.acked = !a.need_ack;              // a new occurrence has to be acknowledged again
            a.acked_ms = 0;
            a.acked_by.clear();
        }
        else a.cleared_ms = ts;
        record(a, ts, now ? "raised" : "cleared");
        changed();
    }

    // The state at the end of the last run, from its newest events. After the newest "raised"
    // there can only be one "cleared" and one "acked", so a few rows are enough.
    void restore(Alarm& a)
    {
        a.active = false; a.acked = true;
        std::vector<LogRow> rows = db.query("name = ?1", { a.name }, 4, true);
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
        if(waiting(a)) { a.held = true; return; }
        const bool now = a.evaluate();
        if(now == a.active) return;
        if(a.active && !now) { a.held = true; return; }
        // A tag that no driver reads - a script's, a schedule's - holds its initial value until the project writes it, a
        // moment after the start: the alarm was raised on it and cleared at once, an unacknowledged pair on every start.
        // It waits kSettleMs for a value; still true then, it is raised.
        if(!device_read(a)) { a.held = true; a.settling = true; return; }
        update(a);
    }
    static constexpr uint32_t kSettleMs = 1500;
};

Alarms::Alarms() : impl_(std::make_unique<Impl>()) {}
Alarms::~Alarms() = default;

void Alarms::clear()
{
    Impl& m = *impl_;
    if(!m.items.empty()) tags().unsubscribe_group(SubGroup::Alarm);
    if(m.hold_timer) { lv_timer_delete(m.hold_timer); m.hold_timer = nullptr; }
    if(m.delay_timer) { lv_timer_delete(m.delay_timer); m.delay_timer = nullptr; }
    m.items.clear();
    m.db.close();
    m.runs.close();
    m.ack_level = 0;
    m.gen++;
}

int Alarms::load(const json* section, const std::string& base_dir, bool read_only)
{
    Impl& m = *impl_;
    clear();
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

    const json* list = jget(*section, "items");
    if(list && list->is_array()) {
        for(const json& aj : *list) {
            auto a = std::make_unique<Alarm>();
            a->name = jstr(aj, "name", "");
            if(a->name.empty()) { HML_WARN("alarm without \"name\" skipped"); continue; }
            bool dup = false;
            for(const auto& o : m.items) dup = dup || o->name == a->name;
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
                if(v->is_string()) { a->value_is_str = true; a->value_str = v->get<std::string>(); a->value_num = std::atof(a->value_str.c_str()); }
                else a->value_num = jscalar_to_number(*v);
            }
            a->message = jstr(aj, "message", a->name);
            a->severity = jstr(aj, "severity", "warning");
            a->equipment = jstr(aj, "equipment", "");
            a->need_ack = jbool(aj, "ack", true);
            a->delay_ms = static_cast<uint32_t>(std::clamp(jnum(aj, "delay_ms", 0), 0.0, 3600000.0));
            a->clear_delay_ms = static_cast<uint32_t>(std::clamp(jnum(aj, "clear_delay_ms", 0), 0.0, 3600000.0));
            a->deadband = std::max(0.0, jnum(aj, "deadband", 0));

            Alarm* raw = a.get();
            Impl* mp = &m;
            a->tag->subscribe(SubGroup::Alarm, [mp, raw](Tag&, const Value&, const void*) { mp->update(*raw); });
            if(a->value_tag) a->value_tag->subscribe(SubGroup::Alarm, [mp, raw](Tag&, const Value&, const void*) { mp->update(*raw); });
            m.items.push_back(std::move(a));
        }
    }
    for(auto& a : m.items) m.restore(*a);
    for(auto& a : m.items) m.start(*a);
    if(std::any_of(m.items.begin(), m.items.end(), [](const auto& a) { return a->delay_ms > 0 || a->clear_delay_ms > 0; }))
        m.delay_timer = lv_timer_create([](lv_timer_t* t) {
            Impl* mp = static_cast<Impl*>(lv_timer_get_user_data(t));
            for(auto& a : mp->items) if(a->pending && !a->held) mp->update(*a);
        }, 200, &m);
    if(std::any_of(m.items.begin(), m.items.end(), [](const auto& a) { return a->held; })) {
        m.hold_since = lv_tick_get();
        m.hold_timer = lv_timer_create([](lv_timer_t* t) {
            Impl* mp = static_cast<Impl*>(lv_timer_get_user_data(t));
            bool still = false;
            for(auto& a : mp->items) {
                if(!a->held) continue;
                if(Impl::waiting(*a)) { still = true; continue; }                  // the PLC: as long as it takes
                // a value came from the PLC (also one equal to the initial value: no change was told), or, for a tag
                // that no driver reads, kHoldMs passed without a value: what the tag says now
                if(Impl::device_read(*a) || lv_tick_elaps(mp->hold_since) >= (a->settling ? Impl::kSettleMs : Impl::kHoldMs)) { a->settling = false; mp->update(*a); }
                else still = true;
            }
            if(!still) { mp->hold_timer = nullptr; lv_timer_delete(t); }
        }, 250, &m);
    }
    m.changed();
    HML_INFO("alarms: %d defined, recording to '%s'", static_cast<int>(m.items.size()), cfg.path.c_str());
    return static_cast<int>(m.items.size());
}

bool Alarms::enabled() const { return impl_->db.is_open(); }
size_t Alarms::count() const { return impl_->items.size(); }
LogDb& Alarms::db() { return impl_->db; }
std::vector<std::pair<int64_t, int64_t>> Alarms::off_periods(int64_t from_ms, int64_t to_ms) { return impl_->runs.off(from_ms, to_ms); }
uint64_t Alarms::generation() const { return impl_->gen; }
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
    for(const auto& a : impl_->items) if(a->current()) out.push_back(a->status());
    std::stable_sort(out.begin(), out.end(), [](const AlarmStatus& x, const AlarmStatus& y) {
        return x.raised_ms != y.raised_ms ? x.raised_ms > y.raised_ms : x.seq > y.seq;
    });
    return out;
}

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
        a->acked_ms = LogDb::now_ms();
        a->acked_by = user;
        m.record(*a, a->acked_ms, "acked", user);
        m.changed();
        return true;
    }
    return false;
}

int Alarms::ack_all(const std::string& user)
{
    std::vector<std::string> names;
    for(const auto& a : impl_->items) if(!a->acked) names.push_back(a->name);
    int n = 0;
    for(const std::string& name : names) n += ack(name, user) ? 1 : 0;
    return n;
}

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

int64_t Alarms::export_csv(std::string path)
{
    if(!impl_->db.is_open()) { HML_ERROR("alarm log: export failed: no alarms are defined"); return -1; }
    std::vector<std::vector<std::string>> rows;
    for(const AlarmEvent& e : query()) rows.push_back({ LogDb::format_time(e.ts_ms), e.name, e.event, e.severity, e.message, e.value, e.user });
    if(path.empty()) path = impl_->db.export_path("alarm-log");
    return LogDb::write_csv(path, { "time", "name", "event", "severity", "message", "value", "user" }, rows);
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
