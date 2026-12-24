#include "locale_fmt.hpp"
#include "shown.hpp"
#include "alarm_view.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <vector>
#include "alarm.hpp"
#include "texts.hpp"
#include "operation_log.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"

namespace hml {
namespace {

constexpr uint32_t kPollMs = 250;

// The colour of a button of the dialogs that is not the main one (Cancel, Close, Back): a dark blue grey. White text on
// it is 7:1; on the grey of the palette it was 2.7:1 (review 3 U11, WCAG asks for 4.5:1).
lv_color_t neutral_button_color() { return lv_color_hex(0x455a64); }

lv_color_t default_severity_color(const std::string& sev)
{
    if(iequals(sev, "critical") || iequals(sev, "error") || iequals(sev, "alarm")) return lv_palette_main(LV_PALETTE_RED);
    if(iequals(sev, "warning")) return lv_palette_darken(LV_PALETTE_AMBER, 2);
    if(iequals(sev, "info")) return lv_palette_main(LV_PALETTE_BLUE);
    return lv_palette_main(LV_PALETTE_GREY);
}

const char* severity_symbol(const std::string& sev)
{
    if(iequals(sev, "critical") || iequals(sev, "error") || iequals(sev, "alarm")) return LV_SYMBOL_WARNING;
    if(iequals(sev, "info")) return LV_SYMBOL_BELL;
    return LV_SYMBOL_WARNING;
}

// "time" column: HH:MM:SS for today's list, MM-DD HH:MM:SS for the history
std::string short_time(int64_t ms, bool with_date)
{
    if(ms <= 0) return "";
    std::string t = LogDb::format_time(ms);               // YYYY-MM-DD HH:MM:SS.mmm
    return t.size() >= 19 ? (with_date ? local_time_text(t.substr(5, 14)) : t.substr(11, 8)) : t;
}

} // namespace

// (alarm_view.hpp: the "No connection" alarm of the runtime, in the language of now)
std::string alarm_message_shown(const std::string& name, const std::string& message)
{
    // (the alarm of a held button's "held_feedback": held_feedback.hpp)
    if(name.rfind(kHeldAlarmPrefix, 0) == 0) {
        const std::string tag = name.substr(std::char_traits<char>::length(kHeldAlarmPrefix));
        for(const std::string& lang : system_languages())
            if(message == held_feedback_message_in(lang, tag)) return held_feedback_message(tag);
        return message;
    }
    if(name.rfind("comm.", 0) != 0) return message;
    const std::string tail = ": " + name.substr(5);
    for(const std::string& lang : system_languages())
        if(message == sys_text_in(lang, "No connection") + tail) return sys_text("No connection") + tail;
    return message;
}

// When a shelving ends, for a list: the time ("14:30"), with the day when that is not today ("12-05 14:30", in the
// order of the display's locale) - "~14:30" for an end weeks away read as this afternoon.
std::string shelved_until_text(int64_t until_ms, int64_t now_ms)
{
    if(until_ms <= 0) return "";
    const std::string t = LogDb::format_time(until_ms), today = LogDb::format_time(now_ms);      // YYYY-MM-DD HH:MM:SS.mmm
    if(t.size() < 16) return t;
    if(t.compare(0, 10, today, 0, 10) == 0) return t.substr(11, 5);
    return (t.compare(0, 4, today, 0, 4) == 0 ? local_time_text(t.substr(5, 5)) : local_time_text(t.substr(0, 10))) + " " + t.substr(11, 5);
}

namespace {
std::string to_lower(std::string s)
{
    for(char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

// "colors": { "<severity>": "#rrggbb", ..., "history": row of the history, "cleared": a cleared row,
//             "text": text on a coloured row, "history_text": text on the history and cleared rows }
struct Colors {
    std::map<std::string, lv_color_t> sev;
    lv_color_t history = lv_palette_lighten(LV_PALETTE_GREY, 3), cleared = lv_palette_lighten(LV_PALETTE_GREY, 2);
    lv_color_t text = lv_color_white(), history_text = lv_color_hex(0x263238);
    void load(const json& w)
    {
        const json* c = jget(w, "colors");
        if(!c || !c->is_object()) return;
        for(auto it = c->begin(); it != c->end(); ++it) {
            if(!it.value().is_string()) continue;
            const std::string k = it.key();
            const lv_color_t col = parse_color(it.value().get<std::string>(), lv_color_black());
            if(k == "history") history = col;
            else if(k == "cleared") cleared = col;
            else if(k == "text") text = col;
            else if(k == "history_text") history_text = col;
            else sev[to_lower(k)] = col;
        }
    }
    lv_color_t of(const std::string& severity) const
    {
        auto it = sev.find(to_lower(severity));
        return it == sev.end() ? default_severity_color(severity) : it->second;
    }
};

bool on_shown_screen(lv_obj_t* obj) { return hml_widget_shown(obj); }

struct Labels {
    std::map<std::string, std::string> m{
        { "unacked", "UNACK" }, { "active", "ACTIVE" }, { "cleared", "CLEARED" }, { "acked", "ACK" },
        { "empty", "No alarms" }, { "idle", "No alarms" }, { "all", "All" }, { "more", "+%d more" },
        { "raised", "raised" }, { "cleared_event", "cleared" }, { "acked_event", "acked" },
        { "shelved", "SHELVED" }, { "shelved_event", "shelved" }, { "unshelved_event", "back from shelf" },
        { "suppressed_event", "suppressed" },
        { "flood", "ALARM FLOOD: %d alarms - most severe first" }, { "flood_event", "flood" }, { "flood_end_event", "flood over" },
        { "first_out", "1ST" },
    };
    std::set<std::string> given;                         // the keys the project wrote
    void load(const json& w)
    {
        // the words of the widget in the language of the system screens ("No alarms" stayed English on a Japanese
        // device); the project's own "labels" over them
        for(auto& [k, v] : m) v = sys_text(v);
        const json* l = jget(w, "labels");
        if(!l || !l->is_object()) return;
        for(auto it = l->begin(); it != l->end(); ++it)
            if(it.value().is_string()) { m[it.key()] = alarm_text_line(texts().resolve(it.value().get<std::string>()), 64); given.insert(it.key()); }
    }
    // "more" with the number: at its %d, else after it. (The label comes from the project: the number is put in by
    // hand, it is never used as a printf format.)
    std::string more(size_t n) const
    {
        std::string s = (*this)["more"];
        const size_t at = s.find("%d");
        return at == std::string::npos ? s + " " + std::to_string(n) : s.replace(at, 2, std::to_string(n));
    }
    const std::string& operator[](const std::string& k) const { static const std::string none; auto it = m.find(k); return it == m.end() ? none : it->second; }
    // the word of a severity: "severity.<name>" of labels, else the name as the alarms write it
    std::string severity(const std::string& sev) const
    {
        auto it = m.find("severity." + sev);
        return it != m.end() ? it->second : alarm_text_line(sev, 24);
    }
};

// What a banner / a list of the current alarms says in place of "No alarms" while n alarms cannot be checked
// (Alarms::watch_unchecked): the runtime's own words, in the language of the system screens, as the badge has them.
std::string alarms_unchecked_text(size_t n)
{
    return std::string(LV_SYMBOL_WARNING " ") + sys_text("Alarms not checked") + ": " + std::to_string(n);
}

lv_obj_t* make_label(lv_obj_t* parent, const std::string& text, lv_color_t color, bool grow = false)
{
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text.c_str());
    lv_obj_set_style_text_color(l, color, 0);
    if(grow) {
        lv_obj_set_flex_grow(l, 1);
        lv_obj_set_width(l, 10);                           // (grows)
        // one line: a long message wrapped and the row cut its first and last lines, both half (review 3 U12). Its first
        // line is shown whole (clipped, not dotted: dots would change the text of the label).
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
        lv_obj_set_height(l, lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
    }
    lv_obj_set_clickable(l, false);
    return l;
}

// ================================================================ alarm_list

// The mark of an alarm with a procedure: a button at the end of its row / of the banner; a tap opens the procedure.
void on_procedure_mark(lv_event_t* e)
{
    const std::string* name = static_cast<const std::string*>(lv_event_get_user_data(e));
    if(name) open_alarm_procedure(*name);
}
void on_procedure_mark_delete(lv_event_t* e) { delete static_cast<std::string*>(lv_event_get_user_data(e)); }
lv_obj_t* procedure_mark(lv_obj_t* parent, const std::string& name, int32_t h, int32_t room)
{
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_size(b, LV_SIZE_CONTENT, h);              // the symbol and the word: what it is, not only an icon
    lv_obj_set_style_min_width(b, 48, 0);
    lv_obj_set_style_pad_ver(b, 0, 0);
    lv_obj_set_style_pad_hor(b, 10, 0);
    lv_obj_t* l = lv_label_create(b);
    // Where there is little room (a banner or a list under 600 px) only the symbol: the word took the room of the
    // message, and on a 220 px banner nothing of it was left (review 3 SAF-6). The message is what matters there.
    const bool narrow = room > 0 && room < 600;
    lv_label_set_text(l, narrow ? LV_SYMBOL_LIST : (LV_SYMBOL_LIST " " + sys_text("Procedure")).c_str());
    lv_obj_center(l);
    auto* n = new std::string(name);
    lv_obj_add_event_cb(b, &on_procedure_mark, LV_EVENT_CLICKED, n);
    lv_obj_add_event_cb(b, &on_procedure_mark_delete, LV_EVENT_DELETE, n);
    return b;
}

struct ListCtx {
    lv_obj_t*   obj = nullptr;
    lv_obj_t*   body = nullptr;
    lv_obj_t*   page_label = nullptr;
    lv_obj_t*   prev = nullptr;
    lv_obj_t*   next = nullptr;
    lv_obj_t*   sev_dd = nullptr;
    lv_timer_t* timer = nullptr;
    bool        history = false;
    int         rows = 50;
    int32_t     row_h = 40;
    bool        ack_on_tap = true;
    bool        shelve_on_hold = true;                   // holding a row offers to shelve it
    bool        procedure = true;                        // a mark on the rows of alarms with a procedure (a tap opens it)
    std::string severity;
    bool        by_severity = false;                     // "order": "severity" (current mode)
    int         days = 0;
    std::vector<std::string> columns{ "time", "message", "state" };
    std::vector<std::string> severities;                 // of the history's dropdown ("" = all)
    Labels      labels;
    Colors      colors;
    uint64_t    seen = 0;                                // generation drawn
    bool        dirty = true;
    int         page = 0;
    std::vector<std::string> row_names;                  // alarm of each row (current mode)

    void refresh(bool force = false)
    {
        const uint64_t g = alarms().generation();
        if(g != seen) dirty = true;
        if(!dirty && !force) return;
        if(!force && !on_shown_screen(obj)) return;      // drawn when the screen is shown
        seen = g;
        dirty = false;
        lv_obj_clean(body);
        row_names.clear();
        if(history) draw_history(); else draw_current();
    }

    lv_obj_t* row(lv_color_t bg, lv_opa_t opa, lv_color_t edge)
    {
        lv_obj_t* r = lv_obj_create(body);
        lv_obj_remove_style_all(r);
        lv_obj_set_size(r, lv_pct(100), row_h);
        lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(r, 8, 0);
        lv_obj_set_style_pad_column(r, 10, 0);
        lv_obj_set_style_bg_color(r, bg, 0);
        lv_obj_set_style_bg_opa(r, opa, 0);
        lv_obj_set_style_border_side(r, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(r, 6, 0);
        lv_obj_set_style_border_color(r, edge, 0);
        lv_obj_set_style_radius(r, 4, 0);
        lv_obj_set_scrollable(r, false);
        lv_obj_set_event_bubble(r, true);
        return r;
    }

    void empty_row(const std::string& text)
    {
        lv_obj_t* l = make_label(body, text, lv_palette_main(LV_PALETTE_GREY));
        lv_obj_set_style_pad_all(l, 8, 0);
    }

    void draw_current()
    {
        std::vector<AlarmStatus> list = alarms().current();
        if(!severity.empty()) list.erase(std::remove_if(list.begin(), list.end(), [&](const AlarmStatus& a) { return !iequals(a.severity, severity); }), list.end());
        // a flood: the most severe first, then the oldest (the first ones are the likely cause), under a line that says so
        const bool flood = alarms().flood();
        if(flood)
            std::stable_sort(list.begin(), list.end(), [](const AlarmStatus& x, const AlarmStatus& y) {
                const int a = Alarms::severity_rank(x.severity), b = Alarms::severity_rank(y.severity);
                return a != b ? a > b : x.raised_ms != y.raised_ms ? x.raised_ms < y.raised_ms : x.seq < y.seq;
            });
        // (newer warnings pushed the one critical alarm below the edge of the list)
        else if(by_severity)
            std::stable_sort(list.begin(), list.end(), [](const AlarmStatus& x, const AlarmStatus& y) { return Alarms::severity_rank(x.severity) > Alarms::severity_rank(y.severity); });
        // the shelved ones after the alarms (they are not alarms now, but they are not hidden either)
        std::stable_partition(list.begin(), list.end(), [](const AlarmStatus& a) { return !a.shelved; });
        if(flood) {
            const int n = static_cast<int>(std::count_if(list.begin(), list.end(), [](const AlarmStatus& a) { return !a.shelved; }));
            std::string t = labels["flood"];
            const size_t at = t.find("%d");                   // (a label of the project: never a printf format)
            if(at != std::string::npos) t.replace(at, 2, std::to_string(n));
            lv_obj_t* l = make_label(body, std::string(LV_SYMBOL_WARNING " ") + t, lv_color_white());
            lv_obj_set_width(l, lv_pct(100));
            lv_obj_set_style_bg_color(l, lv_palette_main(LV_PALETTE_RED), 0);
            lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
            lv_obj_set_style_pad_all(l, 6, 0);
            lv_obj_set_style_radius(l, 4, 0);
        }
        // alarms that cannot be checked now (their device is away or gives no value): said here - "No alarms" was a lie
        if(const size_t n = alarms().unchecked_count()) {
            lv_obj_t* l = make_label(body, alarms_unchecked_text(n), lv_color_black());
            lv_obj_set_width(l, lv_pct(100));
            lv_obj_set_style_bg_color(l, lv_palette_main(LV_PALETTE_AMBER), 0);
            lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
            lv_obj_set_style_pad_all(l, 6, 0);
            lv_obj_set_style_radius(l, 4, 0);
            if(list.empty()) return;
        }
        if(list.empty()) { empty_row(labels["empty"]); return; }
        const size_t shown = std::min(list.size(), static_cast<size_t>(std::max(1, rows)));
        int32_t room = lv_obj_get_width(obj);              // (the procedure mark: the word only where there is room)
        if(room <= 0) { lv_obj_update_layout(obj); room = lv_obj_get_width(obj); }
        for(size_t i = 0; i < shown; i++) {
            const AlarmStatus& a = list[i];
            const lv_color_t sc = colors.of(a.severity);
            // unacknowledged: filled; acknowledged but active: tinted; cleared, not acknowledged: grey with the colour at the edge
            const bool unacked = !a.acked, cleared = !a.active;
            lv_obj_t* r = a.shelved ? row(colors.cleared, LV_OPA_50, sc)
                        : cleared ? row(colors.cleared, LV_OPA_COVER, sc)
                        : unacked ? row(sc, LV_OPA_COVER, sc) : row(sc, LV_OPA_40, sc);
            const lv_color_t fg = cleared ? colors.history_text : colors.text;
            for(const std::string& col : columns) {
                if(col == "time") make_label(r, short_time(a.raised_ms, false), fg);
                else if(col == "severity") make_label(r, std::string(severity_symbol(a.severity)) + " " + labels.severity(a.severity), fg);
                else if(col == "equipment") make_label(r, alarm_text_line(a.equipment, 48), fg);
                else if(col == "message") make_label(r, alarm_text_line(alarm_message_shown(a.name, a.message)), fg, true);
                else if(col == "state") state_label(r, a, fg);
            }
            row_names.push_back(a.name);
            lv_obj_set_user_data(r, reinterpret_cast<void*>(static_cast<intptr_t>(row_names.size())));   // (1-based: its alarm)
            if((ack_on_tap && unacked) || shelve_on_hold) lv_obj_set_clickable(r, true);
            lv_obj_add_event_cb(r, &ListCtx::on_row_click, LV_EVENT_CLICKED, this);
            if(shelve_on_hold) lv_obj_add_event_cb(r, &ListCtx::on_row_hold, LV_EVENT_LONG_PRESSED, this);
            if(procedure && a.has_procedure) procedure_mark(r, a.name, std::max<int32_t>(row_h - 4, 24), room);
        }
        if(list.size() > shown) {
            empty_row(labels.more(list.size() - shown));
        }
        align_columns();
    }

    // Every column but the message as wide as its widest cell, so that the columns line up from row
    // to row (an equipment name or a severity word is not the same length in every row).
    void align_columns()
    {
        const uint32_t n = lv_obj_get_child_count(body);
        for(size_t c = 0; c < columns.size(); c++) {
            if(columns[c] == "message") continue;
            int32_t widest = 0;
            for(uint32_t i = 0; i < n; i++) {
                lv_obj_t* r = lv_obj_get_child(body, static_cast<int32_t>(i));
                if(lv_obj_get_child_count(r) < columns.size()) continue;             // ("+3 more", "No alarms"; a procedure mark comes after the columns)
                lv_obj_t* l = lv_obj_get_child(r, static_cast<int32_t>(c));
                lv_point_t size;
                lv_text_get_size(&size, lv_label_get_text(l), lv_obj_get_style_text_font(l, LV_PART_MAIN),
                                 lv_obj_get_style_text_letter_space(l, LV_PART_MAIN), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                widest = std::max(widest, size.x);
            }
            for(uint32_t i = 0; i < n; i++) {
                lv_obj_t* r = lv_obj_get_child(body, static_cast<int32_t>(i));
                if(lv_obj_get_child_count(r) >= columns.size()) lv_obj_set_width(lv_obj_get_child(r, static_cast<int32_t>(c)), widest);
            }
        }
    }

    void state_label(lv_obj_t* r, const AlarmStatus& a, lv_color_t fg)
    {
        // the state also in words and with a symbol: not only by colour
        const bool unacked = !a.acked, cleared = !a.active;
        if(a.shelved) {
            const std::string until = shelved_until_text(a.shelved_until_ms, alarms().now_ms());
            make_label(r, std::string(LV_SYMBOL_PAUSE " ") + labels["shelved"] + (until.empty() ? "" : " ~" + until), fg);
            return;
        }
        std::string first = a.first_out ? labels["first_out"] + " " : "";
        std::string st = first + (unacked ? std::string(LV_SYMBOL_BELL " ") + labels[cleared ? "cleared" : "unacked"]
                       : std::string(LV_SYMBOL_OK " ") + labels["active"]);
        make_label(r, st, fg);
    }

    int64_t since() const { return days > 0 ? alarms().now_ms() - static_cast<int64_t>(days) * 86400000LL : 0; }

    void draw_history()
    {
        const int per = std::max(1, rows);
        const int64_t total = alarms().history_count(severity, since());
        const int pages = static_cast<int>(std::max<int64_t>(1, (total + per - 1) / per));
        page = std::clamp(page, 0, pages - 1);
        lv_label_set_text(page_label, vformat("%d / %d", page + 1, pages).c_str());
        if(page == 0) lv_obj_add_state(prev, LV_STATE_DISABLED); else lv_obj_remove_state(prev, LV_STATE_DISABLED);
        if(page >= pages - 1) lv_obj_add_state(next, LV_STATE_DISABLED); else lv_obj_remove_state(next, LV_STATE_DISABLED);
        std::vector<AlarmEvent> ev = alarms().history(per, page * per, severity, since());
        if(ev.empty()) { empty_row(labels["empty"]); return; }
        const lv_color_t fg = colors.history_text;
        for(const AlarmEvent& e : ev) {
            lv_obj_t* r = row(colors.history, LV_OPA_COVER, colors.of(e.severity));
            for(const std::string& col : columns) {
                if(col == "time") make_label(r, short_time(e.ts_ms, true), fg);
                else if(col == "severity") make_label(r, std::string(severity_symbol(e.severity)) + " " + labels.severity(e.severity), fg);
                else if(col == "equipment") make_label(r, alarm_text_line(alarms().equipment_of(e.name), 48), fg);
                else if(col == "message") make_label(r, alarm_text_line(alarm_message_shown(e.name, e.message)), fg, true);
                else if(col == "state") {
                    std::string what = e.event == "raised" ? labels["raised"] : e.event == "cleared" ? labels["cleared_event"]
                                     : e.event == "shelved" ? labels["shelved_event"] : e.event == "unshelved" ? labels["unshelved_event"]
                                     : e.event == "suppressed" ? labels["suppressed_event"] : e.event == "flood" ? labels["flood_event"]
                                     : e.event == "flood_end" ? labels["flood_end_event"] : labels["acked_event"];
                    if(e.event == "shelved") {
                        // value: "<until ms> <reason>"
                        const std::string until = short_time(std::atoll(e.value.c_str()), true);
                        if(!until.empty()) what += " ~" + until;
                        if(const size_t sp = e.value.find(' '); sp != std::string::npos) what += " " + alarm_text_line(e.value.substr(sp + 1), 40);
                    }
                    if((e.event == "acked" || e.event == "shelved" || e.event == "unshelved") && !e.user.empty()) what += " (" + alarm_text_line(e.user, 32) + ")";
                    make_label(r, what, fg);
                }
            }
        }
        align_columns();
    }

    static void on_row_click(lv_event_t* e)
    {
        ListCtx* c = static_cast<ListCtx*>(lv_event_get_user_data(e));
        lv_obj_t* r = lv_event_get_current_target_obj(e);
        if(c->history) return;
        const intptr_t idx = reinterpret_cast<intptr_t>(lv_obj_get_user_data(r)) - 1;
        if(idx < 0 || static_cast<size_t>(idx) >= c->row_names.size()) return;
        std::string name = c->row_names[static_cast<size_t>(idx)];   // (the list may be redrawn by the acknowledge)
        const auto st = alarms().status(name);
        // (a tap that does something with the alarm is not the on_click of the list too: on_body_click)
        if(st && st->shelved) { if(c->shelve_on_hold) { lv_event_stop_bubbling(e); open_shelve_dialog(name); } return; }
        if(c->ack_on_tap && st && !st->acked) { lv_event_stop_bubbling(e); ack_alarms_as_operator(name); }
    }
    // A tap on a row (it comes up from the row) or under the rows is a tap on the list: its "on_click" runs. The body took
    // it, and a list that leads to the alarm screen did nothing. (Only the click: a row can go while it is pressed.)
    static void on_body_click(lv_event_t* e) { lv_obj_send_event(static_cast<ListCtx*>(lv_event_get_user_data(e))->obj, LV_EVENT_CLICKED, lv_event_get_param(e)); }
    static void on_row_hold(lv_event_t* e)
    {
        ListCtx* c = static_cast<ListCtx*>(lv_event_get_user_data(e));
        if(c->history) return;
        const intptr_t idx = reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_current_target_obj(e))) - 1;
        if(idx < 0 || static_cast<size_t>(idx) >= c->row_names.size()) return;
        if(lv_indev_t* indev = lv_indev_active()) lv_indev_wait_release(indev);   // (no click after the hold)
        open_shelve_dialog(c->row_names[static_cast<size_t>(idx)]);
    }
    static void on_timer(lv_timer_t* t) { static_cast<ListCtx*>(lv_timer_get_user_data(t))->refresh(); }
    static void on_delete(lv_event_t* e)
    {
        ListCtx* c = static_cast<ListCtx*>(lv_event_get_user_data(e));
        if(c->timer) lv_timer_delete(c->timer);
        delete c;
    }
    static void on_page(lv_event_t* e)
    {
        ListCtx* c = static_cast<ListCtx*>(lv_event_get_user_data(e));
        c->page += lv_event_get_current_target_obj(e) == c->next ? 1 : -1;
        if(c->page < 0) c->page = 0;
        c->refresh(true);
    }
    static void on_severity(lv_event_t* e)
    {
        ListCtx* c = static_cast<ListCtx*>(lv_event_get_user_data(e));
        uint32_t i = lv_dropdown_get_selected(c->sev_dd);
        c->severity = i < c->severities.size() ? c->severities[i] : "";
        c->page = 0;
        c->refresh(true);
    }
};

lv_obj_t* footer_button(lv_obj_t* parent, const char* text, ListCtx* c)
{
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_size(b, 56, 48);                  // (a finger: 48 px, as the system screens)
    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, &ListCtx::on_page, LV_EVENT_CLICKED, c);
    return b;
}

// ================================================================ alarm_banner

struct BannerCtx {
    lv_obj_t*   obj = nullptr;
    lv_obj_t*   label = nullptr;
    lv_obj_t*   mark = nullptr;                          // the procedure of the alarm shown (hidden when it has none)
    std::string mark_for;
    bool        procedure = true;
    lv_timer_t* timer = nullptr;
    bool        blink = true;
    bool        ack_on_tap = false;
    Labels      labels;
    Colors      colors;
    uint64_t    seen = 0;
    bool        captured = false, on = false, lit = true;
    lv_color_t  idle_bg{}, idle_fg{};
    lv_opa_t    idle_opa = LV_OPA_COVER;
    std::string shown;                                   // the alarm shown ("" = none)
    uint32_t    ticks = 0;

    void refresh()
    {
        if(!captured) {                                  // the widget's own look (after its style was applied)
            idle_bg = lv_obj_get_style_bg_color(obj, LV_PART_MAIN);
            idle_opa = lv_obj_get_style_bg_opa(obj, LV_PART_MAIN);
            idle_fg = lv_obj_get_style_text_color(label, LV_PART_MAIN);
            // one line, cut with dots: a long text wrapped, and the second line was cut off by the banner
            lv_obj_set_height(label, lv_font_get_line_height(lv_obj_get_style_text_font(label, LV_PART_MAIN)));
            captured = true;
        }
        const uint64_t g = alarms().generation();
        if(g != seen) {
            seen = g;
            std::vector<AlarmStatus> list = alarms().current();
            list.erase(std::remove_if(list.begin(), list.end(), [](const AlarmStatus& a) { return a.shelved; }), list.end());   // (not alarms now)
            const bool flood = alarms().flood();
            // The one shown: the most severe; of those an unacknowledged one; of those the newest (in a flood the
            // oldest: the first ones are the likely cause). It was the newest unacknowledged whatever its severity -
            // a warning that came after a critical alarm took its place (review 4 SAF15).
            std::stable_sort(list.begin(), list.end(), [flood](const AlarmStatus& x, const AlarmStatus& y) {
                const int a = Alarms::severity_rank(x.severity), b = Alarms::severity_rank(y.severity);
                if(a != b) return a > b;
                if(x.acked != y.acked) return !x.acked;
                if(x.raised_ms != y.raised_ms) return flood ? x.raised_ms < y.raised_ms : x.raised_ms > y.raised_ms;
                return flood ? x.seq < y.seq : x.seq > y.seq;
            });
            const AlarmStatus* top = list.empty() ? nullptr : &list.front();
            on = top != nullptr;
            shown = top ? top->name : "";
            const std::string want = top && top->has_procedure && procedure ? top->name : "";
            if(want != mark_for) {
                if(mark) { lv_obj_delete(mark); mark = nullptr; }
                mark_for = want;
                if(!want.empty()) {
                    if(lv_obj_get_width(obj) <= 0) lv_obj_update_layout(obj);
                    mark = procedure_mark(obj, want, lv_pct(100), lv_obj_get_width(obj));
                }
            }
            if(top) {
                // (a narrow banner: the message without the time - the list has it; review 3 SAF-6)
                const bool narrow = lv_obj_get_width(obj) > 0 && lv_obj_get_width(obj) < 400;
                std::string text = std::string(severity_symbol(top->severity)) + " " + (narrow ? "" : short_time(top->raised_ms, false) + "  ") + alarm_text_line(alarm_message_shown(top->name, top->message));
                // the others: "(+2)", or the project's "more" when it wrote one (it was taken by the list only, #560)
                if(list.size() > 1) text += labels.given.count("more") ? "  " + labels.more(list.size() - 1) : vformat("  (+%d)", static_cast<int>(list.size() - 1));
                if(flood) text = std::string(LV_SYMBOL_WARNING " ") + labels["flood_event"] + "  " + text;
                lv_label_set_text(label, text.c_str());
                lv_obj_set_style_bg_color(obj, colors.of(top->severity), 0);
                lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
                lv_obj_set_style_text_color(label, colors.text, 0);
                blinking = !top->acked;
            }
            else if(const size_t n = alarms().unchecked_count()) {
                // nothing to show, but not "No alarms": alarms cannot be checked now (their device is away or gives no value)
                lv_label_set_text(label, alarms_unchecked_text(n).c_str());
                lv_obj_set_style_bg_color(obj, lv_palette_main(LV_PALETTE_AMBER), 0);
                lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
                lv_obj_set_style_text_color(label, lv_color_black(), 0);
                blinking = false;
            }
            else {
                lv_label_set_text(label, labels["idle"].c_str());
                lv_obj_set_style_bg_color(obj, idle_bg, 0);
                lv_obj_set_style_bg_opa(obj, idle_opa, 0);
                lv_obj_set_style_text_color(label, idle_fg, 0);
                blinking = false;
            }
            lit = true;
        }
        // blink while not acknowledged: the colour goes half way every 500 ms
        if(blink && blinking && ++ticks % 2 == 0) {
            lit = !lit;
            lv_obj_set_style_bg_opa(obj, static_cast<lv_opa_t>(lit ? LV_OPA_COVER : LV_OPA_50), 0);
        }
        else if(!blinking && on && !lit) { lit = true; lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0); }
    }
    bool blinking = false;

    static void on_timer(lv_timer_t* t) { static_cast<BannerCtx*>(lv_timer_get_user_data(t))->refresh(); }
    static void on_click(lv_event_t* e)
    {
        BannerCtx* c = static_cast<BannerCtx*>(lv_event_get_user_data(e));
        if(c->ack_on_tap && !c->shown.empty()) ack_alarms_as_operator(c->shown);
    }
    static void on_delete(lv_event_t* e)
    {
        BannerCtx* c = static_cast<BannerCtx*>(lv_event_get_user_data(e));
        if(c->timer) lv_timer_delete(c->timer);
        all().erase(std::remove(all().begin(), all().end(), c), all().end());
        delete c;
    }
    static std::vector<BannerCtx*>& all() { static std::vector<BannerCtx*> v; return v; }
};

} // namespace

lv_obj_t* build_alarm_list(lv_obj_t* parent, const json& w)
{
    auto* c = new ListCtx();
    c->history = iequals(jstr(w, "mode", "current"), "history");
    c->rows = std::clamp(static_cast<int>(jnum(w, "rows", c->history ? 20 : 50)), 1, 500);
    c->row_h = std::clamp(static_cast<int32_t>(jnum(w, "row_height", 40)), 16, 200);
    c->ack_on_tap = jbool(w, "ack_on_tap", true);
    c->shelve_on_hold = jbool(w, "shelve_on_hold", true);
    c->procedure = jbool(w, "procedure", true);
    c->severity = jstr(w, "severity", "");
    c->by_severity = iequals(jstr(w, "order", "newest"), "severity");
    c->days = std::max(0, static_cast<int>(jnum(w, "days", 0)));
    c->labels.load(w);
    c->colors.load(w);
    if(const json* cols = jget(w, "columns"); cols && cols->is_array()) {
        c->columns.clear();
        for(const json& col : *cols) if(col.is_string()) c->columns.push_back(col.get<std::string>());
    }

    lv_obj_t* obj = lv_obj_create(parent);
    c->obj = obj;
    lv_obj_set_size(obj, lv_pct(100), 240);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(obj, 4, 0);
    lv_obj_set_style_pad_row(obj, 4, 0);
    lv_obj_set_scrollable(obj, false);

    c->body = lv_obj_create(obj);
    lv_obj_remove_style_all(c->body);
    lv_obj_set_width(c->body, lv_pct(100));
    lv_obj_set_flex_grow(c->body, 1);
    lv_obj_set_flex_flow(c->body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c->body, 3, 0);
    lv_obj_set_scrollable(c->body, true);
    lv_obj_set_scroll_dir(c->body, LV_DIR_VER);
    lv_obj_add_event_cb(c->body, &ListCtx::on_body_click, LV_EVENT_CLICKED, c);

    if(c->history) {
        lv_obj_t* foot = lv_obj_create(obj);
        lv_obj_remove_style_all(foot);
        lv_obj_set_size(foot, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(foot, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(foot, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(foot, 8, 0);
        c->prev = footer_button(foot, LV_SYMBOL_LEFT, c);
        c->page_label = lv_label_create(foot);
        c->next = footer_button(foot, LV_SYMBOL_RIGHT, c);
        // the severity filter, unless the widget is fixed to one
        if(c->severity.empty()) {
            c->severities.push_back("");
            std::string opts = c->labels["all"];
            for(const std::string& s : alarms().severities()) { c->severities.push_back(s); opts += "\n" + c->labels.severity(s); }
            c->sev_dd = lv_dropdown_create(foot);
            lv_dropdown_set_options(c->sev_dd, opts.c_str());
            lv_obj_set_width(c->sev_dd, 150);
            lv_obj_add_event_cb(c->sev_dd, &ListCtx::on_severity, LV_EVENT_VALUE_CHANGED, c);
        }
    }

    c->timer = lv_timer_create(&ListCtx::on_timer, kPollMs, c);
    lv_obj_add_event_cb(obj, &ListCtx::on_delete, LV_EVENT_DELETE, c);
    c->refresh(true);
    return obj;
}

lv_obj_t* build_alarm_banner(lv_obj_t* parent, const json& w)
{
    auto* c = new BannerCtx();
    c->blink = jbool(w, "blink", true);
    c->ack_on_tap = jbool(w, "ack_on_tap", false);
    c->procedure = jbool(w, "procedure", true);
    c->labels.load(w);
    c->colors.load(w);
    lv_obj_t* obj = lv_obj_create(parent);
    c->obj = obj;
    lv_obj_set_size(obj, lv_pct(100), 36);
    lv_obj_set_style_pad_hor(obj, 10, 0);
    lv_obj_set_style_pad_ver(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
    // the text, then (when the alarm shown has a procedure) its mark at the right end
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, 8, 0);
    c->label = lv_label_create(obj);
    lv_label_set_long_mode(c->label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(c->label, 1);
    lv_obj_set_flex_grow(c->label, 1);
    lv_label_set_text(c->label, c->labels["idle"].c_str());
    c->timer = lv_timer_create(&BannerCtx::on_timer, kPollMs, c);
    lv_obj_add_event_cb(obj, &BannerCtx::on_click, LV_EVENT_CLICKED, c);
    lv_obj_add_event_cb(obj, &BannerCtx::on_delete, LV_EVENT_DELETE, c);
    BannerCtx::all().push_back(c);
    return obj;
}

void alarm_banners_refresh()
{
    for(BannerCtx* c : BannerCtx::all()) if(c->seen != alarms().generation()) c->refresh();
}

bool alarm_banner_shows(const std::string& alarm)
{
    for(const BannerCtx* c : BannerCtx::all()) {
        if(c->shown != alarm || !hml_widget_shown(c->obj)) continue;
        bool hidden = false;
        for(lv_obj_t* o = c->obj; o && !hidden; o = lv_obj_get_parent(o)) hidden = lv_obj_is_hidden(o);
        if(!hidden) return true;
    }
    return false;
}

int ack_alarms_as_operator(const std::string& name, bool all)
{
    const int level = alarms().ack_level();
    if(!users().allowed(level)) {
        if(lv_indev_t* indev = lv_indev_active()) lv_indev_wait_release(indev);
        users().request_login(level);
        return 0;
    }
    const std::string user = users().name();
    std::string target = name;
    if(!all && target.empty()) {                         // the newest one that is not acknowledged
        for(const AlarmStatus& a : alarms().current()) if(!a.acked) { target = a.name; break; }
        if(target.empty()) return 0;
    }
    const int n = all ? alarms().ack_all(user) : (alarms().ack(target, user) ? 1 : 0);
    if(n > 0) operation_log().record("alarm", all ? "(all)" : target, "", "acked");
    return n;
}

// ================================================================ shelving

namespace {

struct ShelveDialog {
    lv_obj_t*   overlay = nullptr;
    lv_obj_t*   reason_dd = nullptr;
    std::string name;
    std::vector<int> minutes;                            // of the buttons, in order
    std::vector<lv_obj_t*> time_buttons;                 // (greyed until a reason is chosen, when one is asked)

    static std::string duration(int m)
    {
        if(m % 60 == 0) return std::to_string(m / 60) + " " + sys_text("h");
        return std::to_string(m) + " " + sys_text("min");
    }
    void close() { if(overlay) lv_obj_delete_async(overlay); overlay = nullptr; }

    static lv_obj_t* button(lv_obj_t* parent, const std::string& text, bool primary)
    {
        lv_obj_t* b = lv_button_create(parent);
        lv_obj_set_height(b, 48);
        lv_obj_set_style_min_width(b, 96, 0);
        if(!primary) { lv_obj_set_style_bg_color(b, neutral_button_color(), 0); lv_obj_set_style_text_color(b, lv_color_white(), 0); }
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, text.c_str());
        lv_obj_center(l);
        return b;
    }
    static void on_delete(lv_event_t* e) { delete static_cast<ShelveDialog*>(lv_event_get_user_data(e)); }
    static void on_cancel(lv_event_t* e) { static_cast<ShelveDialog*>(lv_event_get_user_data(e))->close(); }
    static void on_back(lv_event_t* e)
    {
        auto* d = static_cast<ShelveDialog*>(lv_event_get_user_data(e));
        if(alarms().unshelve(d->name, users().name())) operation_log().record("alarm", d->name, "", "unshelved");
        d->close();
    }
    static void on_reason(lv_event_t* e)
    {
        auto* d = static_cast<ShelveDialog*>(lv_event_get_user_data(e));
        const bool chosen = lv_dropdown_get_selected(d->reason_dd) > 0;
        for(lv_obj_t* b : d->time_buttons) { if(chosen) lv_obj_remove_state(b, LV_STATE_DISABLED); else lv_obj_add_state(b, LV_STATE_DISABLED); }
    }
    static void on_minutes(lv_event_t* e)
    {
        auto* d = static_cast<ShelveDialog*>(lv_event_get_user_data(e));
        lv_obj_t* b = lv_event_get_current_target_obj(e);
        const int i = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(b)));
        if(i < 0 || static_cast<size_t>(i) >= d->minutes.size()) return;
        std::string reason;
        if(d->reason_dd) {
            const auto& rs = alarms().shelve_reasons();
            const uint32_t sel = lv_dropdown_get_selected(d->reason_dd);   // (0: "(choose a reason)")
            if(sel == 0 || sel > rs.size()) return;
            reason = rs[sel - 1];
        }
        const int m = d->minutes[static_cast<size_t>(i)];
        if(alarms().shelve(d->name, m, users().name(), reason))
            operation_log().record("alarm", d->name, "", "shelved " + std::to_string(m) + " min" + (reason.empty() ? "" : ": " + reason));
        d->close();
    }
};

} // namespace

void open_shelve_dialog(const std::string& name_in)
{
    std::string name = name_in;
    if(name.empty()) {                                   // the newest unacknowledged, else the newest active
        for(const AlarmStatus& a : alarms().current()) if(!a.acked && !a.shelved) { name = a.name; break; }
        if(name.empty()) for(const AlarmStatus& a : alarms().current()) if(a.active) { name = a.name; break; }
    }
    const auto st = alarms().status(name);
    if(!st) return;
    const int level = alarms().shelve_level();
    if(!users().allowed(level)) {
        if(lv_indev_t* indev = lv_indev_active()) lv_indev_wait_release(indev);
        users().request_login(level);
        return;
    }
    auto* d = new ShelveDialog();
    d->name = name;
    // over the screen and its popups: a dimmed layer that takes every touch, and a box in the middle
    d->overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(d->overlay);
    lv_obj_set_size(d->overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(d->overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(d->overlay, LV_OPA_50, 0);
    lv_obj_set_clickable(d->overlay, true);
    lv_obj_add_event_cb(d->overlay, &ShelveDialog::on_delete, LV_EVENT_DELETE, d);
    lv_obj_t* box = lv_obj_create(d->overlay);
    const int32_t w = lv_display_get_horizontal_resolution(lv_obj_get_display(d->overlay));
    lv_obj_set_width(box, std::min<int32_t>(w - 32, 560));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_center(box);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(box, 16, 0);
    lv_obj_set_style_pad_row(box, 12, 0);
    lv_obj_set_scrollable(box, false);

    lv_obj_t* title = lv_label_create(box);
    lv_obj_set_width(title, lv_pct(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(title, (std::string(severity_symbol(st->severity)) + " " + alarm_text_line(alarm_message_shown(st->name, st->message))).c_str());
    lv_obj_t* text = lv_label_create(box);
    lv_obj_set_width(text, lv_pct(100));
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_WRAP);

    // the buttons: the last row of the box (a reason, when one is asked, comes before them)
    auto button_row = [box] {
        lv_obj_t* row = lv_obj_create(box);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_column(row, 8, 0);
        lv_obj_set_style_pad_row(row, 8, 0);
        return row;
    };

    if(st->shelved) {
        lv_obj_t* row = button_row();
        std::string t = sys_text("Shelved until") + " " + short_time(st->shelved_until_ms, true);
        if(!st->shelved_by.empty()) t += " (" + alarm_text_line(st->shelved_by, 32) + ")";
        if(!st->shelve_reason.empty()) t += "\n" + alarm_text_line(st->shelve_reason, 80);
        lv_label_set_text(text, t.c_str());
        lv_obj_add_event_cb(ShelveDialog::button(row, sys_text("Cancel"), false), &ShelveDialog::on_cancel, LV_EVENT_CLICKED, d);
        lv_obj_add_event_cb(ShelveDialog::button(row, sys_text("Bring back now"), true), &ShelveDialog::on_back, LV_EVENT_CLICKED, d);
        return;
    }
    if(!st->shelvable) {
        lv_obj_t* row = button_row();
        lv_label_set_text(text, sys_text("This alarm cannot be shelved.").c_str());
        lv_obj_add_event_cb(ShelveDialog::button(row, sys_text("Close"), false), &ShelveDialog::on_cancel, LV_EVENT_CLICKED, d);
        return;
    }
    lv_label_set_text(text, (sys_text("Shelve") + ": " + sys_text("Not raised for the time chosen, then it comes back by itself.")).c_str());
    if(const auto& rs = alarms().shelve_reasons(); !rs.empty()) {
        lv_obj_t* rr = lv_obj_create(box);
        lv_obj_remove_style_all(rr);
        lv_obj_set_size(rr, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(rr, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(rr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(rr, 8, 0);
        lv_label_set_text(lv_label_create(rr), sys_text("Reason").c_str());
        d->reason_dd = lv_dropdown_create(rr);
        // (nothing chosen at first: the first reason was taken for every shelve that nobody chose one for)
        std::string opts = sys_text("(choose a reason)");
        for(const std::string& r : rs) opts += "\n" + alarm_text_line(texts().resolve(r), 60);
        lv_dropdown_set_options(d->reason_dd, opts.c_str());
        lv_obj_add_event_cb(d->reason_dd, &ShelveDialog::on_reason, LV_EVENT_VALUE_CHANGED, d);
        lv_obj_set_height(d->reason_dd, 48);
        lv_obj_set_flex_grow(d->reason_dd, 1);
    }
    lv_obj_t* row = button_row();
    lv_obj_add_event_cb(ShelveDialog::button(row, sys_text("Cancel"), false), &ShelveDialog::on_cancel, LV_EVENT_CLICKED, d);
    d->minutes = alarms().shelve_minutes();
    for(size_t i = 0; i < d->minutes.size(); i++) {
        lv_obj_t* b = ShelveDialog::button(row, ShelveDialog::duration(d->minutes[i]), true);
        lv_obj_set_user_data(b, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
        lv_obj_add_event_cb(b, &ShelveDialog::on_minutes, LV_EVENT_CLICKED, d);
        if(d->reason_dd) lv_obj_add_state(b, LV_STATE_DISABLED);
        d->time_buttons.push_back(b);
    }
}

// ================================================================ procedure

namespace {

struct ProcedureDialog {
    lv_obj_t*      overlay = nullptr;
    lv_obj_t*      step_label = nullptr;              // "Step 2 / 4"
    lv_obj_t*      content = nullptr;                 // the text and the picture of the step
    lv_obj_t*      back = nullptr;
    lv_obj_t*      next = nullptr;
    lv_obj_t*      done = nullptr;
    std::string    name;
    AlarmProcedure proc;
    std::string    base_dir;
    size_t         page = 0;
    bool           wide = false;                      // text and picture side by side

    void close() { if(overlay) lv_obj_delete_async(overlay); overlay = nullptr; }

    static lv_obj_t* button(lv_obj_t* parent, const std::string& text, bool primary)
    {
        lv_obj_t* b = lv_button_create(parent);
        lv_obj_set_height(b, 48);
        lv_obj_set_style_min_width(b, 96, 0);
        if(!primary) { lv_obj_set_style_bg_color(b, neutral_button_color(), 0); lv_obj_set_style_text_color(b, lv_color_white(), 0); }
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, text.c_str());
        lv_obj_center(l);
        return b;
    }

    void show()
    {
        const size_t n = proc.steps.size();
        page = std::min(page, n - 1);
        lv_label_set_text(step_label, (sys_text("Step") + " " + std::to_string(page + 1) + " / " + std::to_string(n)).c_str());
        if(page == 0) lv_obj_add_state(back, LV_STATE_DISABLED); else lv_obj_remove_state(back, LV_STATE_DISABLED);
        const bool last = page + 1 >= n;
        lv_obj_set_hidden(next, last);
        lv_obj_set_hidden(done, !last);
        lv_obj_clean(content);
        lv_obj_scroll_to(content, 0, 0, LV_ANIM_OFF);
        const AlarmProcedureStep& st = proc.steps[page];
        lv_obj_update_layout(overlay);
        const int32_t cw = lv_obj_get_content_width(content), ch = lv_obj_get_content_height(content);
        if(!st.text.empty()) {
            lv_obj_t* t = lv_label_create(content);
            lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
            lv_label_set_text(t, st.text.c_str());
            lv_obj_set_width(t, st.image.empty() || !wide ? lv_pct(100) : lv_pct(42));
        }
        if(st.image.empty()) return;
        bool own = false;
        const char* src = ui_image_src(base_dir, st.image, &own);
        if(!src) { lv_label_set_text(lv_label_create(content), (LV_SYMBOL_IMAGE " " + sys_text("Picture not found") + ": " + alarm_text_line(st.image, 80)).c_str()); return; }
        lv_obj_t* img = lv_image_create(content);
        lv_image_set_src(img, src);
        if(own) return;                                   // a JPEG / BMP: its own size (the area scrolls)
        // a PNG: as large as fits, without going past the area (its proportions kept)
        lv_image_header_t h;
        if(lv_image_decoder_get_info(src, &h) != LV_RESULT_OK || h.w == 0 || h.h == 0) return;
        const int32_t pad = lv_obj_get_style_pad_column(content, LV_PART_MAIN);
        const int32_t aw = wide && !st.text.empty() ? cw - cw * 42 / 100 - pad : cw;
        int32_t ah = ch;
        if(!wide && !st.text.empty()) {                   // below the text: what is left, but at least half the area
            lv_obj_update_layout(content);
            ah = std::max<int32_t>(ch / 2, ch - lv_obj_get_height(lv_obj_get_child(content, 0)) - lv_obj_get_style_pad_row(content, LV_PART_MAIN));
        }
        const double k = std::min(static_cast<double>(aw) / h.w, static_cast<double>(ah) / h.h);
        lv_obj_set_size(img, std::max<int32_t>(1, static_cast<int32_t>(h.w * k)), std::max<int32_t>(1, static_cast<int32_t>(h.h * k)));
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CONTAIN);
    }

    static void on_delete(lv_event_t* e) { delete static_cast<ProcedureDialog*>(lv_event_get_user_data(e)); }
    static void on_close(lv_event_t* e) { static_cast<ProcedureDialog*>(lv_event_get_user_data(e))->close(); }
    static void on_back(lv_event_t* e) { auto* d = static_cast<ProcedureDialog*>(lv_event_get_user_data(e)); if(d->page > 0) { d->page--; d->show(); } }
    static void on_next(lv_event_t* e) { auto* d = static_cast<ProcedureDialog*>(lv_event_get_user_data(e)); d->page++; d->show(); }
    static void on_done(lv_event_t* e)
    {
        auto* d = static_cast<ProcedureDialog*>(lv_event_get_user_data(e));
        operation_log().record("alarm", d->name, "", "procedure done");
        d->close();
    }
};

} // namespace

void open_alarm_procedure(const std::string& name_in)
{
    std::string name = name_in;
    if(name.empty()) {                                   // the newest unacknowledged with a procedure, else the newest active one
        for(const AlarmStatus& a : alarms().current()) if(!a.acked && !a.shelved && a.has_procedure) { name = a.name; break; }
        if(name.empty()) for(const AlarmStatus& a : alarms().current()) if(a.active && a.has_procedure) { name = a.name; break; }
    }
    const auto st = alarms().status(name);
    auto proc = alarms().procedure(name);
    if(!st || !proc || proc->steps.empty()) return;
    if(lv_indev_t* indev = lv_indev_active()) lv_indev_wait_release(indev);   // (the tap that opened it does not press a button of it)
    operation_log().record("alarm", name, "", "procedure opened");

    auto* d = new ProcedureDialog();
    d->name = name;
    d->proc = std::move(*proc);
    d->base_dir = alarms().base_dir();
    // over everything, nearly the whole display: a small panel (480x320) needs the room for the text and the picture
    d->overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(d->overlay);
    lv_obj_set_size(d->overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(d->overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(d->overlay, LV_OPA_50, 0);
    lv_obj_set_clickable(d->overlay, true);
    lv_obj_add_event_cb(d->overlay, &ProcedureDialog::on_delete, LV_EVENT_DELETE, d);
    lv_display_t* disp = lv_obj_get_display(d->overlay);
    const int32_t dw = lv_display_get_horizontal_resolution(disp), dh = lv_display_get_vertical_resolution(disp);
    d->wide = dw >= 640 && dw > dh;
    lv_obj_t* box = lv_obj_create(d->overlay);
    // (review 3 U13: at 1920x1080 it was 960x1064 for three lines of text. At most 3:4 of its width high - a picture
    // still has the room - and a procedure of text alone only as high as its longest step: see the end)
    const int32_t box_w = std::min<int32_t>(dw - 16, 960), box_h = std::min<int32_t>(dh - 16, std::max<int32_t>(box_w * 3 / 4, 240));
    lv_obj_set_size(box, box_w, box_h);
    lv_obj_center(box);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(box, dw < 640 ? 8 : 12, 0);
    lv_obj_set_style_pad_row(box, 6, 0);
    lv_obj_set_scrollable(box, false);

    // the alarm and which step
    lv_obj_t* head = lv_obj_create(box);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, 8, 0);
    lv_obj_t* title = lv_label_create(head);
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(title, 1);
    lv_obj_set_flex_grow(title, 1);
    lv_label_set_text(title, (std::string(severity_symbol(st->severity)) + " " + alarm_text_line(alarm_message_shown(st->name, st->message))).c_str());
    lv_obj_set_style_text_color(title, default_severity_color(st->severity), 0);
    d->step_label = lv_label_create(head);

    d->content = lv_obj_create(box);
    lv_obj_remove_style_all(d->content);
    lv_obj_set_width(d->content, lv_pct(100));
    lv_obj_set_flex_grow(d->content, 1);
    lv_obj_set_flex_flow(d->content, d->wide ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(d->content, 6, 0);
    lv_obj_set_style_pad_column(d->content, 12, 0);
    lv_obj_set_scrollable(d->content, true);

    if(!d->proc.contact.empty()) {
        lv_obj_t* c = lv_label_create(box);
        lv_obj_set_width(c, lv_pct(100));
        lv_label_set_long_mode(c, LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_text(c, (LV_SYMBOL_CALL " " + sys_text("Contact") + ": " + alarm_text_line(d->proc.contact, 120)).c_str());
    }

    lv_obj_t* row = lv_obj_create(box);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_add_event_cb(ProcedureDialog::button(row, sys_text("Close"), false), &ProcedureDialog::on_close, LV_EVENT_CLICKED, d);
    lv_obj_t* gap = lv_obj_create(row);
    lv_obj_remove_style_all(gap);
    lv_obj_set_size(gap, 1, 1);
    lv_obj_set_flex_grow(gap, 1);
    d->back = ProcedureDialog::button(row, LV_SYMBOL_LEFT " " + sys_text("Back"), false);
    lv_obj_add_event_cb(d->back, &ProcedureDialog::on_back, LV_EVENT_CLICKED, d);
    d->next = ProcedureDialog::button(row, sys_text("Next") + " " LV_SYMBOL_RIGHT, true);
    lv_obj_add_event_cb(d->next, &ProcedureDialog::on_next, LV_EVENT_CLICKED, d);
    d->done = ProcedureDialog::button(row, LV_SYMBOL_OK " " + sys_text("Done"), true);
    lv_obj_add_event_cb(d->done, &ProcedureDialog::on_done, LV_EVENT_CLICKED, d);
    // Text alone: the box as high as the longest step needs (the same for every step: the buttons do not jump while
    // paging), never higher than above. A step with a picture keeps all the room.
    if(std::none_of(d->proc.steps.begin(), d->proc.steps.end(), [](const AlarmProcedureStep& s) { return !s.image.empty(); })) {
        lv_obj_update_layout(d->overlay);
        const int32_t room = lv_obj_get_content_height(d->content);
        lv_obj_t* probe = lv_label_create(d->content);
        lv_label_set_long_mode(probe, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_width(probe, lv_obj_get_content_width(d->content));
        int32_t need = 2 * lv_font_get_line_height(lv_obj_get_style_text_font(probe, LV_PART_MAIN));
        for(const AlarmProcedureStep& s : d->proc.steps) {
            lv_label_set_text(probe, s.text.c_str());
            lv_obj_update_layout(probe);
            need = std::max(need, lv_obj_get_height(probe));
        }
        lv_obj_delete(probe);
        if(need < room) lv_obj_set_height(box, box_h - (room - need));
    }
    d->show();
}

void register_alarm_actions()
{
    ui().register_action("alarm.ack", [](const std::string& arg) { ack_alarms_as_operator(arg); });
    ui().register_action("alarm.ack_all", [](const std::string&) { ack_alarms_as_operator("", true); });
    ui().register_action("alarm.shelve", [](const std::string& arg) { open_shelve_dialog(arg); });
    ui().register_action("alarm.procedure", [](const std::string& arg) { open_alarm_procedure(arg); });
}

} // namespace hml
