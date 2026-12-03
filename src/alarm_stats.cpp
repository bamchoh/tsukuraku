#include "alarm_stats.hpp"
#include <algorithm>
#include <map>
#include "util.hpp"

namespace hml {

std::vector<AlarmStat> alarm_stats(const std::vector<AlarmEvent>& events, int64_t from_ms, int64_t to_ms, int64_t now_ms,
                                   const std::set<std::string>& active_now, AlarmSort sort, const std::string& severity,
                                   const std::vector<std::pair<int64_t, int64_t>>& off)
{
    // (up to now means now included: an alarm raised in this very millisecond is counted)
    const bool to_now = to_ms <= 0 || to_ms > now_ms;
    if(to_now) to_ms = now_ms;
    if(from_ms < 0) from_ms = 0;
    struct Run { AlarmStat st; bool open = false; int64_t since = 0; };
    std::map<std::string, Run> runs;
    // a stretch [a, b) of an alarm: its part inside the span
    // (the stretches while the runtime was off are left out: an alarm active at the stop is restored
    // at the start, but nobody knows the plant meanwhile - it counted the hours the HMI was switched off)
    auto add = [&](Run& r, int64_t a, int64_t b) {
        a = std::max(a, from_ms);
        b = std::min(b, to_ms);
        if(b <= a) return;                                   // outside the span, or the clock went backwards
        int64_t piece_from = a, longest = 0;
        for(const auto& o : off) {
            if(o.second <= piece_from || o.first >= b) continue;
            if(o.first > piece_from) { r.st.active_ms += o.first - piece_from; longest = std::max(longest, o.first - piece_from); }
            piece_from = std::max(piece_from, o.second);
        }
        if(b > piece_from) { r.st.active_ms += b - piece_from; longest = std::max(longest, b - piece_from); }
        r.st.longest_ms = std::max(r.st.longest_ms, longest);
    };
    int64_t last_seen = 0;                                   // when the log last said anything (the runtime was alive then)
    // (every event is looked at, also those after the span: an alarm that was active at the end of
    // the span and cleared later was active to the end of the span)
    for(const AlarmEvent& e : events) {
        if(e.event == "raised" || e.event == "cleared") {
            Run& r = runs[e.name];
            r.st.name = e.name;
            r.st.message = e.message;
            r.st.severity = e.severity;
            if(e.event == "raised") {
                if(r.open) add(r, r.since, std::max(r.since, std::min(last_seen, e.ts_ms)));      // (its "cleared" is missing)
                r.open = true;
                r.since = e.ts_ms;
                if(e.ts_ms >= from_ms && (e.ts_ms < to_ms || (to_now && e.ts_ms == to_ms))) { r.st.count++; r.st.last_raised_ms = e.ts_ms; }
            }
            else if(r.open) {
                add(r, r.since, e.ts_ms);
                r.open = false;
            }
        }
        last_seen = std::max(last_seen, e.ts_ms);
    }
    std::vector<AlarmStat> out;
    for(auto& [name, r] : runs) {
        r.st.active_now = active_now.count(name) > 0;
        if(r.open) add(r, r.since, r.st.active_now ? to_ms : std::max(r.since, last_seen));
        if(r.st.count == 0 && r.st.active_ms == 0) continue;
        if(!severity.empty() && !iequals(r.st.severity, severity)) continue;
        out.push_back(std::move(r.st));
    }
    std::sort(out.begin(), out.end(), [sort](const AlarmStat& a, const AlarmStat& b) {
        if(sort == AlarmSort::Time) { if(a.active_ms != b.active_ms) return a.active_ms > b.active_ms; if(a.count != b.count) return a.count > b.count; }
        else { if(a.count != b.count) return a.count > b.count; if(a.active_ms != b.active_ms) return a.active_ms > b.active_ms; }
        return a.name < b.name;
    });
    return out;
}

std::vector<AlarmStat> alarm_stats_recent(int days, const std::set<std::string>& active_now, AlarmSort sort, const std::string& severity, int64_t now_ms)
{
    if(!alarms().enabled()) return {};
    if(now_ms <= 0) now_ms = LogDb::now_ms();
    const int64_t from = days > 0 ? now_ms - static_cast<int64_t>(days) * 86400000LL : 0;
    // (every event up to now: what was raised before the span may still be active in it)
    std::vector<AlarmEvent> events;
    for(const LogRow& r : alarms().db().query("ts <= ?1 AND event != 'acked'", { now_ms }, 0, false)) {       // id, ts, name, event, severity, message, value, user
        if(r.size() < 6) continue;
        AlarmEvent e;
        e.ts_ms = r[1].i;
        e.name = r[2].str(); e.event = r[3].str(); e.severity = r[4].str(); e.message = r[5].str();
        events.push_back(std::move(e));
    }
    // (ids follow the order of writing; a clock set back must not reorder what happened)
    return alarm_stats(events, from, 0, now_ms, active_now, sort, severity, alarms().off_periods(from, now_ms));
}

AlarmKpis alarm_kpis(const std::vector<AlarmEvent>& events, int64_t from_ms, int64_t to_ms, int64_t now_ms,
                     const std::set<std::string>& active_now, const std::set<std::string>& messages, int flood_count)
{
    AlarmKpis k;
    if(to_ms <= 0 || to_ms > now_ms) to_ms = now_ms;
    if(from_ms <= 0) from_ms = events.empty() ? to_ms : std::min(events.front().ts_ms, to_ms);
    k.span_ms = std::max<int64_t>(0, to_ms - from_ms);
    constexpr int64_t kWindow = 600000, kMinute = 60000, kDay = 86400000;
    std::vector<int64_t> raises;                              // in the span, in order
    std::map<std::string, std::vector<int64_t>> by_name;
    std::map<std::string, int64_t> last_raise;                // (any time: an alarm active for days was raised before the span)
    for(const AlarmEvent& e : events) {
        if(e.event != "raised" || messages.count(e.name)) continue;
        last_raise[e.name] = e.ts_ms;
        if(e.ts_ms < from_ms || e.ts_ms > to_ms) continue;
        raises.push_back(e.ts_ms);
        by_name[e.name].push_back(e.ts_ms);
    }
    std::sort(raises.begin(), raises.end());                  // (a clock set back: the order of writing is not the order of time)
    k.raised = static_cast<int>(raises.size());
    if(k.span_ms > 0) k.per_day = static_cast<double>(k.raised) * kDay / static_cast<double>(std::max<int64_t>(k.span_ms, kWindow));
    // the most within any 10 minutes (a window that moves from raise to raise)
    for(size_t i = 0, j = 0; i < raises.size(); i++) {
        while(raises[i] - raises[j] >= kWindow) j++;
        k.peak_10min = std::max(k.peak_10min, static_cast<int>(i - j + 1));
    }
    // the 10-minute stretches of the span that hold a flood: flood_count raises or more, as the runtime counts
    const int64_t stretches = std::max<int64_t>(1, (k.span_ms + kWindow - 1) / kWindow);
    std::map<int64_t, int> per_stretch;
    for(int64_t t : raises) per_stretch[(t - from_ms) / kWindow]++;
    int64_t flooded = 0;
    for(const auto& [s, n] : per_stretch) if(alarm_flood_reached(n, flood_count)) flooded++;
    k.flood_pct = k.raised ? 100.0 * static_cast<double>(flooded) / static_cast<double>(stretches) : 0;
    // chattering: 3 raises within a minute
    for(auto& [name, ts] : by_name) {
        std::sort(ts.begin(), ts.end());
        for(size_t i = 2; i < ts.size(); i++)
            if(ts[i] - ts[i - 2] < kMinute) { k.chattering_names.push_back(name); break; }
    }
    // standing: active now, raised more than a day ago
    for(const std::string& name : active_now) {
        if(messages.count(name)) continue;
        auto it = last_raise.find(name);
        if(it != last_raise.end() && now_ms - it->second > kDay) k.standing_names.push_back(name);
    }
    std::sort(k.standing_names.begin(), k.standing_names.end());
    k.chattering = static_cast<int>(k.chattering_names.size());
    k.standing = static_cast<int>(k.standing_names.size());
    return k;
}

AlarmKpis alarm_kpis_recent(int days, const std::set<std::string>& active_now, const std::set<std::string>& messages, int flood_count, int64_t now_ms)
{
    if(!alarms().enabled()) return {};
    if(now_ms <= 0) now_ms = LogDb::now_ms();
    const int64_t from = days > 0 ? now_ms - static_cast<int64_t>(days) * 86400000LL : 0;
    std::vector<AlarmEvent> events;
    for(const LogRow& r : alarms().db().query("ts <= ?1 AND event = 'raised'", { now_ms }, 0, false)) {
        if(r.size() < 4) continue;
        AlarmEvent e;
        e.ts_ms = r[1].i;
        e.name = r[2].str(); e.event = r[3].str();
        events.push_back(std::move(e));
    }
    return alarm_kpis(events, from, 0, now_ms, active_now, messages, flood_count);
}

std::string alarm_duration_text(int64_t ms)
{
    if(ms < 0) ms = 0;
    const int64_t s = (ms + 500) / 1000;
    return vformat("%lld:%02d:%02d", static_cast<long long>(s / 3600), static_cast<int>(s / 60 % 60), static_cast<int>(s % 60));
}

std::string csv_safe_text(const std::string& s)
{
    if(s.empty()) return s;
    const char c = s[0];
    return (c == '=' || c == '+' || c == '-' || c == '@' || c == '\t' || c == '\r') ? "'" + s : s;
}

int64_t alarm_stats_export(const std::vector<AlarmStat>& stats, std::string path, std::string* written)
{
    if(path.empty()) {
        if(!alarms().enabled()) return -1;
        path = alarms().db().export_path("alarm-summary");
    }
    std::vector<std::vector<std::string>> rows;
    for(const AlarmStat& s : stats) {
        rows.push_back({ csv_safe_text(s.name), csv_safe_text(alarm_text_line(s.message)), csv_safe_text(s.severity), std::to_string(s.count),
                         std::to_string((s.active_ms + 500) / 1000), std::to_string((s.longest_ms + 500) / 1000), s.active_now ? "1" : "0" });
    }
    const int64_t n = LogDb::write_csv(path, { "name", "message", "severity", "count", "active_s", "longest_s", "active_now" }, rows);
    if(n >= 0 && written) *written = path;
    return n;
}

} // namespace hml
