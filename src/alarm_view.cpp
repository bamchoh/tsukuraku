#include "locale_fmt.hpp"
#include "shown.hpp"
#include "alarm_view.hpp"
#include <algorithm>
#include <cctype>
#include <map>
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
    void load(const json& w)
    {
        const json* l = jget(w, "labels");
        if(!l || !l->is_object()) return;
        for(auto it = l->begin(); it != l->end(); ++it) if(it.value().is_string()) m[it.key()] = alarm_text_line(texts().resolve(it.value().get<std::string>()), 64);
    }
    const std::string& operator[](const std::string& k) const { static const std::string none; auto it = m.find(k); return it == m.end() ? none : it->second; }
    // the word of a severity: "severity.<name>" of labels, else the name as the alarms write it
    std::string severity(const std::string& sev) const
    {
        auto it = m.find("severity." + sev);
        return it != m.end() ? it->second : alarm_text_line(sev, 24);
    }
};

lv_obj_t* make_label(lv_obj_t* parent, const std::string& text, lv_color_t color, bool grow = false)
{
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text.c_str());
    lv_obj_set_style_text_color(l, color, 0);
    if(grow) {
        lv_obj_set_flex_grow(l, 1);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(l, 10);                           // (grows; dots instead of wrapping)
    }
    lv_obj_set_clickable(l, false);
    return l;
}

// ================================================================ alarm_list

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
    std::string severity;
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
        if(list.empty()) { empty_row(labels["empty"]); return; }
        const size_t shown = std::min(list.size(), static_cast<size_t>(std::max(1, rows)));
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
                else if(col == "message") make_label(r, alarm_text_line(a.message), fg, true);
                else if(col == "state") state_label(r, a, fg);
            }
            row_names.push_back(a.name);
            lv_obj_set_user_data(r, reinterpret_cast<void*>(static_cast<intptr_t>(row_names.size())));   // (1-based: its alarm)
            if((ack_on_tap && unacked) || shelve_on_hold) lv_obj_set_clickable(r, true);
            lv_obj_add_event_cb(r, &ListCtx::on_row_click, LV_EVENT_CLICKED, this);
            if(shelve_on_hold) lv_obj_add_event_cb(r, &ListCtx::on_row_hold, LV_EVENT_LONG_PRESSED, this);
        }
        if(list.size() > shown) {
            // (the label comes from the project: put the number in by hand, never use it as a printf format)
            std::string more = labels["more"];
            size_t at = more.find("%d");
            std::string n = std::to_string(list.size() - shown);
            empty_row(at == std::string::npos ? more + " " + n : more.replace(at, 2, n));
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
                if(lv_obj_get_child_count(r) != columns.size()) continue;            // ("+3 more", "No alarms")
                lv_obj_t* l = lv_obj_get_child(r, static_cast<int32_t>(c));
                lv_point_t size;
                lv_text_get_size(&size, lv_label_get_text(l), lv_obj_get_style_text_font(l, LV_PART_MAIN),
                                 lv_obj_get_style_text_letter_space(l, LV_PART_MAIN), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                widest = std::max(widest, size.x);
            }
            for(uint32_t i = 0; i < n; i++) {
                lv_obj_t* r = lv_obj_get_child(body, static_cast<int32_t>(i));
                if(lv_obj_get_child_count(r) == columns.size()) lv_obj_set_width(lv_obj_get_child(r, static_cast<int32_t>(c)), widest);
            }
        }
    }

    void state_label(lv_obj_t* r, const AlarmStatus& a, lv_color_t fg)
    {
        // the state also in words and with a symbol: not only by colour
        const bool unacked = !a.acked, cleared = !a.active;
        if(a.shelved) {
            const std::string until = short_time(a.shelved_until_ms, false);
            make_label(r, std::string(LV_SYMBOL_PAUSE " ") + labels["shelved"] + (until.size() >= 5 ? " ~" + until.substr(0, 5) : ""), fg);
            return;
        }
        std::string first = a.first_out ? labels["first_out"] + " " : "";
        std::string st = first + (unacked ? std::string(LV_SYMBOL_BELL " ") + labels[cleared ? "cleared" : "unacked"]
                       : std::string(LV_SYMBOL_OK " ") + labels["active"]);
        make_label(r, st, fg);
    }

    int64_t since() const { return days > 0 ? LogDb::now_ms() - static_cast<int64_t>(days) * 86400000LL : 0; }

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
                else if(col == "message") make_label(r, alarm_text_line(e.message), fg, true);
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
        if(st && st->shelved) { if(c->shelve_on_hold) open_shelve_dialog(name); return; }
        if(c->ack_on_tap) ack_alarms_as_operator(name);
    }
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
            const AlarmStatus* top = nullptr;
            const bool flood = alarms().flood();
            if(flood)                                    // a flood: the most severe, the oldest of them
                std::stable_sort(list.begin(), list.end(), [](const AlarmStatus& x, const AlarmStatus& y) {
                    const int a = Alarms::severity_rank(x.severity), b = Alarms::severity_rank(y.severity);
                    return a != b ? a > b : x.raised_ms != y.raised_ms ? x.raised_ms < y.raised_ms : x.seq < y.seq;
                });
            for(const AlarmStatus& a : list) if(!a.acked) { top = &a; break; }       // newest unacknowledged
            if(!top) for(const AlarmStatus& a : list) if(a.active) { top = &a; break; }
            on = top != nullptr;
            shown = top ? top->name : "";
            if(top) {
                std::string text = std::string(severity_symbol(top->severity)) + " " + short_time(top->raised_ms, false) + "  " + alarm_text_line(top->message);
                if(list.size() > 1) text += vformat("  (+%d)", static_cast<int>(list.size() - 1));
                if(flood) text = std::string(LV_SYMBOL_WARNING " ") + labels["flood_event"] + "  " + text;
                lv_label_set_text(label, text.c_str());
                lv_obj_set_style_bg_color(obj, colors.of(top->severity), 0);
                lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
                lv_obj_set_style_text_color(label, colors.text, 0);
                blinking = !top->acked;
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
        delete c;
    }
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
    c->severity = jstr(w, "severity", "");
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
    c->labels.load(w);
    c->colors.load(w);
    lv_obj_t* obj = lv_obj_create(parent);
    c->obj = obj;
    lv_obj_set_size(obj, lv_pct(100), 36);
    lv_obj_set_style_pad_hor(obj, 10, 0);
    lv_obj_set_style_pad_ver(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
    c->label = lv_label_create(obj);
    lv_label_set_long_mode(c->label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(c->label, lv_pct(100));
    lv_obj_align(c->label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_label_set_text(c->label, c->labels["idle"].c_str());
    c->timer = lv_timer_create(&BannerCtx::on_timer, kPollMs, c);
    lv_obj_add_event_cb(obj, &BannerCtx::on_click, LV_EVENT_CLICKED, c);
    lv_obj_add_event_cb(obj, &BannerCtx::on_delete, LV_EVENT_DELETE, c);
    return obj;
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
        if(!primary) lv_obj_set_style_bg_color(b, lv_palette_main(LV_PALETTE_GREY), 0);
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
    static void on_minutes(lv_event_t* e)
    {
        auto* d = static_cast<ShelveDialog*>(lv_event_get_user_data(e));
        lv_obj_t* b = lv_event_get_current_target_obj(e);
        const int i = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(b)));
        if(i < 0 || static_cast<size_t>(i) >= d->minutes.size()) return;
        std::string reason;
        if(d->reason_dd) {
            const auto& rs = alarms().shelve_reasons();
            const uint32_t sel = lv_dropdown_get_selected(d->reason_dd);
            if(sel < rs.size()) reason = rs[sel];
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
    lv_label_set_text(title, (std::string(severity_symbol(st->severity)) + " " + alarm_text_line(st->message)).c_str());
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
        std::string opts;
        for(const std::string& r : rs) opts += (opts.empty() ? "" : "\n") + alarm_text_line(texts().resolve(r), 60);
        lv_dropdown_set_options(d->reason_dd, opts.c_str());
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
    }
}

void register_alarm_actions()
{
    ui().register_action("alarm.ack", [](const std::string& arg) { ack_alarms_as_operator(arg); });
    ui().register_action("alarm.ack_all", [](const std::string&) { ack_alarms_as_operator("", true); });
    ui().register_action("alarm.shelve", [](const std::string& arg) { open_shelve_dialog(arg); });
}

} // namespace hml
