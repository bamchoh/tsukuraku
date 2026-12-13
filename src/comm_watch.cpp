#include "comm_watch.hpp"
#include <algorithm>
#include <map>
#include <set>
#include "alarm.hpp"
#include "alarm_view.hpp"
#include "badge.hpp"
#include "driver.hpp"
#include "system_i18n.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "util.hpp"

namespace hml {
namespace {
bool s_badge_on = true;
std::string s_text;
std::map<std::string, uint32_t> s_down_since;            // driver name -> since when (ms) it is down
// a driver that is connected: since which connection, how many rounds it had read then, and when that was
struct Up { uint64_t epoch = 0, polls = 0; uint32_t since = 0; };
std::map<std::string, Up> s_up;
std::set<const Tag*> s_no_value;                         // the tags whose device gives no value now (tag_no_value)
std::set<const Tag*> s_no_value_said;                    // ... that the log was told about
std::set<std::string> s_lost;                            // the drivers whose sys.comm.lost.<name> is 1 now
std::set<std::string> s_old;                             // the connected drivers with old values now (values_old_units)
std::set<const Tag*> s_old_tags;                         // ... the tags they read from the units that are old
std::set<std::pair<std::string, int>> s_old_said;        // driver, unit (-1: the driver) that the log was told about
std::set<std::string> s_old_advised;                     // ... whose slow rounds the log was told what to do about
// a driver that is down (s_down_since): the connection (Driver::link_epoch) it was seen connected on, not read yet, in
// this episode - 0 once a connection of the episode went without a read (a device that takes the connection and does
// not answer: "No connection" to the end of the episode, not a line that changes at every try)
std::map<std::string, uint64_t> s_reading;

// The tag, or one it is made from ("from", Tag::sources: #718), is in the set
bool in_or_from(const std::set<const Tag*>& set, const Tag& t, int depth = 0)
{
    if(set.count(&t)) return true;
    if(depth < 8) for(const Tag* s : t.sources()) if(in_or_from(set, *s, depth + 1)) return true;
    return false;
}

// The tag is read by a driver (by a unit of it) whose values are old now.
bool old_tag(const Tag& t) { return in_or_from(s_old_tags, t); }

// "'line'" / "'line' unit 2" / "'line' units 1, 2, 4" - for the log (one line a driver)
std::string old_part(const std::string& driver, const std::vector<int>& units)
{
    std::string out = "'" + driver + "'";
    if(units.empty() || units[0] < 0) return out;
    out += units.size() > 1 ? " units " : " unit ";
    for(size_t i = 0; i < units.size(); i++) out += (i ? ", " : "") + std::to_string(units[i]);
    return out;
}

// The driver has been connected long enough to have read everything once: two complete rounds (the first may have been
// under way when the connection was counted), or kNoValueMs for one that does not read in rounds.
bool settled(const Driver& d, uint32_t now)
{
    if(d.link_state() != 1) { s_up.erase(d.name()); return false; }
    auto it = s_up.find(d.name());
    if(it == s_up.end() || it->second.epoch != d.link_epoch()) {
        s_up[d.name()] = Up{ d.link_epoch(), d.link_polls(), now };
        return false;
    }
    return d.link_polls_cyclically() ? d.link_polls() >= it->second.polls + 2 : now - it->second.since >= kNoValueMs;
}

void set_tag(const char* name, const Value& v)
{
    Tag* t = tags().find(name);
    if(!t) { tags().create(name, v.type, &v, false, 0, 0); return; }
    if(t->get().format() != v.format()) t->set(v, nullptr);
}

// "a, b (+2)": what fits a corner of the screen
std::string some(const std::vector<std::string>& names)
{
    std::string out;
    for(size_t i = 0; i < names.size() && i < 2; i++) out += (i ? ", " : "") + names[i];
    if(names.size() > 2) out += vformat(" (+%d)", static_cast<int>(names.size() - 2));
    return out;
}
} // namespace

void comm_watch_configure(const json* comm_warning, const json* reopen_min)
{
    s_badge_on = !(comm_warning && comm_warning->is_boolean() && !comm_warning->get<bool>());
    s_down_since.clear();
    s_up.clear();
    s_no_value.clear();
    s_no_value_said.clear();
    s_lost.clear();
    s_old.clear();
    s_old_tags.clear();
    s_old_said.clear();
    s_old_advised.clear();
    s_reading.clear();
    set_tag("sys.comm.down", Value::number(0, TagType::Int));
    set_tag("sys.comm.old", Value::number(0, TagType::Int));
    set_tag("sys.comm.drivers", Value::string(""));
    set_tag("sys.comm.no_value", Value::number(0, TagType::Int));
    set_tag("sys.comm.no_value_tags", Value::string(""));
    badge_configure(reopen_min);
    badge_set(BadgeSource::Comm, {}, {}, 0);
    s_text.clear();
}

static std::string device_down(const Tag& t, const std::vector<std::string>& down, int depth)
{
    const std::string d = t.device_driver();
    if(!d.empty() && std::find(down.begin(), down.end(), d) != down.end()) return d;
    if(depth < 8) for(const Tag* s : t.sources()) if(std::string n = device_down(*s, down, depth + 1); !n.empty()) return n;
    return std::string();
}
std::string comm_device_down(const Tag& t, const std::vector<std::string>& down) { return device_down(t, down, 0); }

void comm_watch_poll(uint32_t now)
{
    std::string names;
    std::vector<std::string> down_names, parked;
    std::set<std::string> reading;                          // the down drivers that are connected and read their device
    int down = 0;
    std::map<std::string, std::pair<bool, bool>> state;     // driver -> connected, settled
    // sys.comm.lost.<driver>: not connected now - without the grace time: the "No connection" alarm of the driver
    // (alarm.hpp) watches it and has its own delays. A driver that is gone (System > Drivers) has lost nothing.
    std::set<std::string> lost;
    // (connected but not read on that connection yet - the start, a reconnect: the values are the old ones, so it is
    // not back yet: Driver::link_read)
    for(Driver* d : drivers().all()) if(d->link_state() >= 0 && !d->link_read()) lost.insert(d->name());
    for(const std::string& n : lost) if(!s_lost.count(n) || !tags().find(kCommLostTagPrefix + n)) set_tag((kCommLostTagPrefix + n).c_str(), Value::number(1, TagType::Bool));
    for(const std::string& n : s_lost) if(!lost.count(n)) set_tag((kCommLostTagPrefix + n).c_str(), Value::number(0, TagType::Bool));
    s_lost = std::move(lost);
    for(Driver* d : drivers().all()) {
        state[d->name()] = { d->link_read(), settled(*d, now) };
        if(d->link_state() < 0 || d->link_read()) { s_down_since.erase(d->name()); s_reading.erase(d->name()); continue; }
        auto it = s_down_since.emplace(d->name(), now).first;
        // (connected, the device not read on this connection yet - a large project's first read: its lamp is on, the
        // badge says "Connected, reading", not "No connection" - #483, Q2-8)
        if(d->link_state() == 1) {
            auto r = s_reading.emplace(d->name(), d->link_epoch()).first;
            if(r->second != d->link_epoch()) r->second = 0;
        }
        else if(auto r = s_reading.find(d->name()); r != s_reading.end()) r->second = 0;
        if(now - it->second < kCommGraceMs) continue;          // (connecting at the start, a short drop)
        down++;
        names += (names.empty() ? "" : ", ") + d->name();
        down_names.push_back(d->name());
        if(d->link_state() == 1 && s_reading[d->name()] == d->link_epoch()) reading.insert(d->name());
        // (a driver that is not started - an address that names no device - looked like a cable fault: its line says why, review 5 Z10)
        if(d->parked()) parked.push_back(d->name() + ": " + driver_parked_text(d->parked_why()));
    }
    set_tag("sys.comm.down", Value::number(down, TagType::Int));
    set_tag("sys.comm.drivers", Value::string(names));
    // Connected and read, but the values were read too long ago (Driver::values_old_units: writes that starve the reads, a
    // device that answers slowly; unit by unit when the driver has several - #523): greyed as without a connection, the
    // alarms on them not checked; writes go on.
    struct Old { Driver* d; std::vector<Driver::OldValues> units; uint32_t ms; };
    std::map<std::string, Old> old;                         // driver -> its old units, the longest ago it read (ms)
    for(Driver* d : drivers().all()) {
        if(!d->link_read()) continue;
        std::vector<Driver::OldValues> units = d->values_old_units();
        if(units.empty()) continue;
        uint32_t ms = 0;
        for(const auto& u : units) ms = std::max(ms, u.ms);
        old[d->name()] = Old{ d, std::move(units), ms };
    }
    s_old.clear();
    s_old_tags.clear();
    std::set<std::pair<std::string, int>> old_now;
    for(const auto& [n, o] : old) {
        s_old.insert(n);
        std::vector<int> fresh;                             // (the units that are old from now on)
        uint32_t ms = 0;
        for(const auto& u : o.units) {
            old_now.insert({ n, u.unit });
            if(s_old_said.insert({ n, u.unit }).second) { fresh.push_back(u.unit); ms = std::max(ms, u.ms); }
        }
        if(!fresh.empty())
            HML_WARN("driver %s: the values are old - read %u s ago, no round of reading within its time (writes that keep coming, "
                     "or a device that answers slowly): its tags are shown greyed, and alarms on them are not checked",
                     old_part(n, fresh).c_str(), static_cast<unsigned>(ms / 1000));
    }
    if(!old.empty()) {
        for(const Tag* t : tags().all()) {
            const std::string by = t->device_driver();
            auto o = by.empty() ? old.end() : old.find(by);
            if(o == old.end() || !t->read_by(by)) continue;
            if(std::any_of(o->second.units.begin(), o->second.units.end(), [&](const Driver::OldValues& u) { return u.unit < 0 || o->second.d->unit_reads_tag(u.unit, *t); }))
                s_old_tags.insert(t);
        }
    }
    // the rounds themselves are slow (not writes that starve them): what to do - once an episode (the slow round may
    // end after the values were said to be old)
    for(Driver* d : drivers().all()) {
        if(!s_old.count(d->name()) || s_old_advised.count(d->name())) continue;
        const std::string advice = d->values_old_advice();
        if(advice.empty()) continue;
        s_old_advised.insert(d->name());
        HML_WARN("driver '%s': %s", d->name().c_str(), advice.c_str());
    }
    for(auto it = s_old_advised.begin(); it != s_old_advised.end();) it = s_old.count(*it) ? std::next(it) : s_old_advised.erase(it);
    std::map<std::string, std::vector<int>> in_time;        // (driver -> the units read in time again: one line a driver)
    for(auto it = s_old_said.begin(); it != s_old_said.end();) {
        if(old_now.count(*it)) { ++it; continue; }
        in_time[it->first].push_back(it->second);
        it = s_old_said.erase(it);
    }
    for(const auto& [n, units] : in_time) HML_INFO("driver %s: the values are read in time again", old_part(n, units).c_str());
    set_tag("sys.comm.old", Value::number(static_cast<double>(old.size()), TagType::Int));
    // The tags a connected device gives no value for: the read is refused (the driver says so), or nothing has come
    // although everything was read (an address the PLC does not have). They held their initial value, shown as good.
    std::set<const Tag*> none;
    std::string none_names;
    for(const Tag* t : tags().all()) {
        // (the tag's device, connected - one that is not is said as such - and refusing it or done reading; one that only
        // writes it ("wo") gives it no value to wait for)
        // (#732: twice a second over every tag - what is cheap first: most tags are read and not refused. The device
        // looked up once, under its lock)
        const bool refused = t->device_refused();
        if(!refused && !t->waiting_for_device()) continue;
        const auto dev = t->device();
        if(dev->name.empty() || !dev->reads) continue;
        const std::string& by = dev->name;
        const auto st = state.find(by);
        if(st == state.end() || !st->second.first) continue;
        if(!(refused || st->second.second)) continue;
        none.insert(t);
        if(none.size() <= 3) none_names += (none_names.empty() ? "" : ", ") + t->name();
        if(s_no_value_said.insert(t).second)
            HML_WARN("tag '%s' (driver '%s'): the device gives no value for it (the address is refused, or nothing was read) - "
                     "it is shown greyed, and alarms on it are not checked", t->name().c_str(), by.c_str());
    }
    for(auto it = s_no_value_said.begin(); it != s_no_value_said.end();) {
        if(none.count(*it)) { ++it; continue; }
        if(!tag_device_offline(**it)) HML_INFO("tag '%s': the device gives its value again", (*it)->name().c_str());
        it = s_no_value_said.erase(it);
    }
    if(none.size() > 3) none_names += vformat(" (+%d)", static_cast<int>(none.size() - 3));
    s_no_value = std::move(none);
    set_tag("sys.comm.no_value", Value::number(static_cast<double>(s_no_value.size()), TagType::Int));
    set_tag("sys.comm.no_value_tags", Value::string(none_names));
    // (the tag's device is away - for longer than the grace time: a short drop does not un-suppress an alarm)
    const size_t unchecked = alarms().watch_unchecked([](const Tag& t) { return in_or_from(s_no_value, t); }, [&](const Tag& t) {
        return !comm_device_down(t, down_names).empty();
    }, [](const Tag& t) { return old_tag(t); });

    // The sign in the corner (badge.hpp): a line for each kind. A driver whose "No connection" alarm is what an alarm
    // banner on the screen shows now is left out of the quiet form of its line: the banner is the sentence.
    std::vector<BadgeLine> lines;
    std::vector<std::string> problems;
    const std::string mark = LV_SYMBOL_WARNING " ";
    if(down) {
        std::vector<std::string> unsaid, unsaid_reading;
        std::vector<std::string> cut, cut_reading;            // (the ones that are not started have a line of their own)
        for(const std::string& n : down_names) {
            problems.push_back("comm:" + n);
            const bool own = std::any_of(parked.begin(), parked.end(), [&](const std::string& p) { return p.compare(0, n.size() + 1, n + ":") == 0; });
            if(own) continue;
            const bool r = reading.count(n) > 0;
            (r ? cut_reading : cut).push_back(n);
            if(!alarm_banner_shows("comm." + n)) (r ? unsaid_reading : unsaid).push_back(n);
        }
        const std::string head = mark + sys_text("No connection") + ": ";
        if(!cut.empty()) lines.push_back({ head + some(cut), unsaid.empty() ? "" : head + some(unsaid) });
        const std::string head_reading = mark + sys_text("Connected, reading") + ": ";
        if(!cut_reading.empty()) lines.push_back({ head_reading + some(cut_reading), unsaid_reading.empty() ? "" : head_reading + some(unsaid_reading) });
        for(const std::string& p : parked) lines.push_back({ mark + p, mark + p });
    }
    // a part of a connected device that does not answer (a Modbus unit on a shared line): which one - its tags are in
    // the "No value" line (Driver::not_answering)
    for(Driver* d : drivers().all()) {
        if(!d->link_read()) continue;
        for(const std::string& part : d->not_answering()) {
            problems.push_back("no answer:" + d->name() + ":" + part);
            const std::string line = mark + d->name() + " " + part + ": " + sys_text("no answer");
            lines.push_back({ line, line });
        }
    }
    // (one line a driver; its old units named: "line unit 2: values old ...", "line unit 1, unit 2 (+2): ...")
    for(const auto& [n, o] : old) {
        std::vector<std::string> parts;
        for(const auto& u : o.units) {
            if(u.unit < 0) { problems.push_back("old:" + n); continue; }
            parts.push_back("unit " + std::to_string(u.unit));
            problems.push_back("old:" + n + ":" + parts.back());
        }
        const std::string who = parts.empty() ? n : n + " " + some(parts);
        const std::string line = mark + who + ": " + vformat(sys_text("values old (last read %d s ago)").c_str(), static_cast<int>(o.ms / 1000));
        lines.push_back({ line, line });
    }
    if(!s_no_value.empty()) {
        for(const Tag* t : s_no_value) problems.push_back("no value:" + t->name());
        const std::string line = mark + sys_text("No value") + ": " + none_names;
        lines.push_back({ line, line });
    }
    if(unchecked) {
        const std::string line = mark + sys_text("Alarms not checked") + vformat(": %d", static_cast<int>(unchecked));
        lines.push_back({ line, line });
    }
    s_text.clear();
    for(const BadgeLine& l : lines) s_text += (s_text.empty() ? "" : "\n") + l.text;
    if(!s_badge_on) { lines.clear(); problems.clear(); }
    badge_set(BadgeSource::Comm, std::move(lines), problems, now);
    ui().show_stale([](const Tag& t) { return tag_device_offline(t) || in_or_from(s_no_value, t) || old_tag(t); });
}

bool tag_no_value(const Tag& t) { return in_or_from(s_no_value, t); }
bool tag_values_old(const Tag& t) { return old_tag(t); }
bool tag_current(const Tag& t)
{
    return !t.waiting_for_device() && !tag_device_offline(t) && !in_or_from(s_no_value, t) && !old_tag(t);
}

void comm_watch_start()
{
    lv_timer_create([](lv_timer_t*) { comm_watch_poll(millis()); }, 500, nullptr);
    badge_start();
}

std::string comm_watch_text() { return s_text; }

} // namespace hml
