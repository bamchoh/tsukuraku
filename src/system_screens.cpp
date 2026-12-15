// System settings, how the screens look: the menu ("__system") and one screen per page ("__system_<id>") as screen
// JSON with the normal widgets, sized for the display; the same look for the pages that build their rows
// themselves; the colours of a light theme. (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <algorithm>
#include "system_i18n.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "lvgl.h"

namespace hml {

// ---------------------------------------------------------------- how the screens look
//
// The menu: the pages in a few groups, one group at a time as tiles in two columns. A group
// fits the screen (also 480x320), so that the menu does not scroll: a finger that wants to
// scroll cannot open a page by accident. Where a group is longer (many drivers) it scrolls,
// and the strip at the right edge has nothing in it to press.
// A page: a bar at the top with "back", the title and Apply - what acts is not in the list
// that scrolls. The list has the same empty strip at its right edge; the other buttons of a
// page are in a bar at the bottom.
namespace {

struct Group { const char* title; };
const Group kGroups[] = { { "Device" }, { "Connection" }, { "Notify" }, { "Service" } };
constexpr int kGroupCount = 4;

int group_of(const std::string& id)
{
    if(id.rfind("driver_", 0) == 0 || id == "device" || id == "monitor" || id == "transfers") return 1;
    if(id == "mail" || id == "upload" || id == "schedule") return 2;
    if(id == "deploy" || id == "storage" || id == "keys" || id == "remote" || id == "oplog" || id == "syslog") return 3;
    return 0;                                        // about, network, display, sound, users and what a project adds
}

const char* icon_of(const std::string& id)
{
    if(id == "about") return LV_SYMBOL_HOME;
    if(id == "network") return LV_SYMBOL_WIFI;
    if(id == "time") return LV_SYMBOL_REFRESH;
    if(id == "display") return LV_SYMBOL_IMAGE;
    if(id == "sound" || id == "soundcfg") return LV_SYMBOL_VOLUME_MAX;
    if(id == "users") return LV_SYMBOL_EYE_OPEN;
    if(id.rfind("driver_", 0) == 0) return LV_SYMBOL_SHUFFLE;
    if(id == "device") return LV_SYMBOL_EDIT;
    if(id == "monitor") return LV_SYMBOL_LIST;
    if(id == "transfers") return LV_SYMBOL_LOOP;
    if(id == "mail") return LV_SYMBOL_ENVELOPE;
    if(id == "upload") return LV_SYMBOL_UPLOAD;
    if(id == "schedule") return LV_SYMBOL_BELL;
    if(id == "deploy") return LV_SYMBOL_DOWNLOAD;
    if(id == "storage") return LV_SYMBOL_USB;
    if(id == "keys") return LV_SYMBOL_KEYBOARD;
    if(id == "remote") return LV_SYMBOL_VIDEO;
    if(id == "oplog") return LV_SYMBOL_EDIT;
    if(id == "syslog") return LV_SYMBOL_FILE;
    return LV_SYMBOL_SETTINGS;
}

// The pages that build their rows themselves (Deploy, Keys, Storage, Users, Tags, Device ...)
// get the same look as the others here, in one place: their rows become tiles, their buttons
// and texts take the colours of the system screens. What a row contains and in which order is
// the page's and is not touched.
// ---- the light palette
namespace light {
struct Pair { const char* dark; const char* light; };
// what lies behind: the screen, the bars, the rows and tiles, what is pressed
const Pair kBack[] = {
    { "#10151c", "#eef1f5" }, { "#141a22", "#eef1f5" }, { "#19212c", "#eef1f5" },
    { "#1b2430", "#dde4ec" }, { "#1f2a38", "#dde4ec" },
    { "#222d3b", "#ffffff" }, { "#22303f", "#ffffff" }, { "#2b3848", "#cfd8e3" }, { "#2a323c", "#e3e8ee" },
    { "#2c3e50", "#d3dbe5" }, { "#3a4a5e", "#d3dbe5" }, { "#455a64", "#d3dbe5" }, { "#37474f", "#d3dbe5" },
    { "#2f4a6b", "#bbdefb" },
    { "#4a3a10", "#fff3cd" }, { "#4a1c1c", "#fde0e0" },
    { "#12372a", "#d1e7dd" }, { "#1f7a4d", "#a3cfbb" }, { "#3d3208", "#fff3cd" }, { "#997404", "#ffe69c" }, { "#0d2f52", "#cfe2ff" }, { "#1c5fa8", "#9ec5fe" },   // the message of a page
};
// what is read
const Pair kText[] = {
    { "#ffffff", "#16202b" }, { "#eef3f8", "#263442" }, { "#cfd8e3", "#263442" },
    { "#9fb3c8", "#5b6b7c" }, { "#8fa3b8", "#5b6b7c" }, { "#6f7c8a", "#5b6b7c" }, { "#b0bac4", "#5b6b7c" },
    { "#90caf9", "#1565c0" }, { "#a5d6a7", "#2e7d32" },
    { "#8fd9b0", "#0a3622" }, { "#ffda6a", "#664d03" }, { "#9ec5fe", "#052c65" },
    { "#ffc107", "#9a5b00" }, { "#ffcc80", "#9a5b00" }, { "#ffb74d", "#9a5b00" }, { "#ffb300", "#9a5b00" },
};
template <size_t N> const char* find(const Pair (&t)[N], const std::string& c)
{
    for(const Pair& p : t) if(iequals(c, p.dark)) return p.light;
    return nullptr;
}
void walk(json& w, bool on_colour)
{
    if(w.is_array()) { for(json& c : w) walk(c, on_colour); return; }
    if(!w.is_object()) return;
    // A button with a colour of its own (the accent, red, green) keeps its white text; a button
    // that was a dark grey becomes a light grey, and its text dark.
    const bool button = jstr(w, "type", "") == "button";
    const std::string bg = w.contains("style") && w["style"].is_object() ? jstr(w["style"], "bg_color", "") : "";
    const bool grey = !bg.empty() && find(kBack, bg);
    const bool coloured = button ? !grey : (on_colour && bg.empty());
    for(auto it = w.begin(); it != w.end(); ++it) {
        if(it.key().rfind("style", 0) != 0 || !it.value().is_object()) continue;
        json& st = it.value();
        const bool checked = it.key() == "style_checked";
        for(const char* key : { "bg_color", "border_color" })
            if(const json* c = jget(st, key); c && c->is_string()) {
                if(checked && iequals(c->get<std::string>(), "#1565c0")) st[key] = "#90caf9";   // (chosen: light blue under dark text)
                else if(const char* to = find(kBack, c->get<std::string>())) st[key] = to;
            }
        if(coloured && it.key() != "style_disabled") continue;       // (a button that cannot be pressed is grey, whatever its colour)
        if(const json* c = jget(st, "text_color"); c && c->is_string())
            if(const char* to = find(kText, c->get<std::string>())) st["text_color"] = to;
    }
    // colours that follow a tag ("bind": { "bg_color": { "map": { ... } } }): the row that is chosen, the mark of a tab
    if(w.contains("bind") && w["bind"].is_object())
        for(auto it = w["bind"].begin(); it != w["bind"].end(); ++it) {
            const bool text = it.key() == "text_color";
            if((!text && it.key() != "bg_color" && it.key() != "border_color") || !it.value().is_object() || !it.value().contains("map")) continue;
            for(auto& m : it.value()["map"].items())
                if(m.value().is_string())
                    if(const char* to = text ? find(kText, m.value().get<std::string>()) : find(kBack, m.value().get<std::string>())) m.value() = to;
        }
    if(button && grey) {
        if(!w.contains("style_label") || !w["style_label"].is_object()) w["style_label"] = json::object();
        if(!w["style_label"].contains("text_color")) w["style_label"]["text_color"] = "#16202b";
    }
    if(w.contains("children")) walk(w["children"], coloured);
}
} // namespace light

// The width a name of a setting needs in the language of the system screens: a Japanese name
// is wider than the English one the row was laid out for (a kana or kanji is as wide as the
// font is high), and a name that breaks in the middle of a word reads badly. Never less than
// asked for, and no more than `most` (then it wraps, as before).
int label_width(const std::string& text, int asked, int font, int most)
{
    if(system_language() == "en") return asked;
    int wide = 0, narrow = 0;
    for(size_t i = 0; i < text.size(); i++) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if((c & 0xC0) == 0x80) continue;                          // (not the first byte of a character)
        if(c >= 0xE3) wide++; else narrow++;
    }
    const int need = wide * font + narrow * (font * 6 / 10) + 6;
    return std::max(asked, std::min(need, most));
}

void restyle(json& w, bool top, bool compact, const std::string& accent)
{
    if(w.is_array()) { for(json& c : w) restyle(c, top, compact, accent); return; }
    if(!w.is_object()) return;
    static const char* kTile = "#222d3b";
    static const char* kNeutral = "#3a4a5e";
    const std::string type = jstr(w, "type", "");
    for(const char* key : { "text", "placeholder" })
        if(const json* t = jget(w, key); t && t->is_string()) w[key] = sys_text(t->get<std::string>());
    if(type == "label" && w.contains("text") && w.contains("w") && w["w"].is_number())
        w["w"] = label_width(w["text"].get<std::string>(), w["w"].get<int>(), 14, compact ? 170 : 240);
    if(!w.contains("style") || !w["style"].is_object()) w["style"] = json::object();
    json& st = w["style"];
    const std::string bgc = jstr(st, "bg_color", ""), tc = jstr(st, "text_color", "");
    if(tc == "#9fb3c8") st["text_color"] = "#8fa3b8";
    else if(tc == "#ffffff") st["text_color"] = "#eef3f8";
    if(type == "button") {
        st["radius"] = 8;
        st["shadow_width"] = 0;
        if(const json* h = jget(w, "h"); h && h->is_number() && h->get<double>() < 44) w["h"] = 44;   // (a finger, also on the smallest screen)
        if(const json* bw = jget(w, "w"); bw && bw->is_number() && bw->get<double>() < 44) w["w"] = 44;
        if(bgc == "#2c3e50" || bgc == "#455a64" || bgc == "#37474f") st["bg_color"] = kNeutral;
        else if(bgc == "#1565c0") st["bg_color"] = accent;
    }
    else if(type == "panel") {
        const bool plain = st.contains("bg_opa") && st["bg_opa"].is_number() && st["bg_opa"].get<double>() == 0;
        if(plain && top) {                           // a row of the page: a tile
            st.erase("bg_opa");
            st["bg_color"] = kTile;
            st["radius"] = 8;
            st["pad"] = compact ? 6 : 10;
        }
        else if(bgc == "#22303f" || bgc == "#2c3e50") { st["bg_color"] = kTile; st["radius"] = 8; }
    }
    if(st.empty()) w.erase("style");
    if(w.contains("children")) restyle(w["children"], false, compact, accent);
}

} // namespace

void system_light_palette(json& screen) { light::walk(screen, false); }

std::vector<json> SystemSettings::screens(int width, int height) const
{
    const bool compact = width < 600;
    const bool large = width >= 1100;                // a big screen: everything a size up
    // What is touched is at least 48 px high, also on a 3.5 inch screen of 480x320 (48 px are
    // 7.4 mm there; the usual advice is 7 - 10 mm for a finger). What is read is at least 14 px.
    const int touch_h = large ? 56 : 48;
    const int header_h = compact ? 52 : large ? 68 : 56;
    const int font = large ? 16 : 14;
    const int title_font = compact ? 18 : large ? 24 : 20;
    // The keyboard: rows of keys as high as what else is touched (review 3 U16: 43 px at 480x320). Narrow gaps on a small
    // screen give the keys the width there is - twelve keys in a row of 480 px are still only about 35 px wide.
    const int kb_pad = compact ? 3 : 6, kb_gap = compact ? 3 : 6;
    const int kb_h = std::max(height * (compact ? 60 : 45) / 100, 4 * touch_h + 3 * kb_gap + 2 * kb_pad);
    const int margin = compact ? 8 : large ? 16 : 12;
    const int gutter = compact ? 22 : large ? 36 : 30;   // the strip at the right edge of a list: for scrolling, nothing to press
    const int gap = compact ? 6 : large ? 10 : 8;
    // On a wide screen the content is a column in the middle, not stretched from edge to edge:
    // lines stay short enough to read and what belongs together stays together. The bars at the
    // top and at the bottom still go over the whole width; what is in them follows the column.
    const int col_w = std::min(width, large ? 1040 : 880);
    const int col_x = (width - col_w) / 2;
    const char* bg = "#10151c";
    const char* bar = "#19212c";
    const char* tile = "#222d3b";
    const char* text = "#eef3f8";
    const char* muted = "#8fa3b8";
    const std::string accent = accent_;

    // "back", the title and - for a form - Apply: always there, never in what scrolls
    auto header = [&](const std::string& title, const std::string& apply_page, const std::string& page_id) {
        json children = json::array({
            json{ { "type", "button" }, { "align", "left_mid" }, { "text", LV_SYMBOL_LEFT }, { "w", header_h + 4 }, { "h", header_h - 6 },
                  { "style", { { "bg_color", tile }, { "radius", 8 }, { "shadow_width", 0 } } }, { "style_label", { { "font", font + 2 } } },
                  { "on_click", apply_page.empty() ? json{ { "action", "back" } } : json{ { "action", "call" }, { "fn", "system.leave" }, { "arg", apply_page } } } },
        });
        // The clock of the device, in the head of every system screen: what is set here (a
        // schedule, the time a screen goes dark) is set against it. The date too where there is room.
        // (as wide as its word needs: "Übernehmen" is longer than "Apply")
        const int apply_min = compact ? 96 : large ? 150 : 120;
        const int apply_w = apply_page.empty() ? 0 : label_width(sys_text("Apply"), apply_min - 28, font + 2, 170) + 28;
        const int clock_w = compact ? 72 : large ? 200 : 170;
        // The place of the runtime's sign ("No connection" ..., badge.hpp) between the title and the clock: its symbol
        // is there while something is wrong, and covers nothing - in the corner of the display it lay over Apply and
        // the clock. As wide as a finger.
        const int sign_w = compact ? 44 : 48;
        const int right_w = clock_w + 8 + (apply_w ? apply_w + 8 : 0);
        const int title_w = std::max(60, col_w - 2 * margin - (header_h + 16) - right_w - sign_w - 8);
        children.push_back(json{ { "type", "label" }, { "align", "left_mid" }, { "x", header_h + 16 }, { "w", title_w }, { "long_mode", "dots" }, { "text", sys_text(title) },
                                 { "style", { { "font", title_font }, { "text_color", text } } } });
        json clock{ { "type", "label" }, { "align", "right_mid" }, { "x", -(apply_w ? apply_w + 8 : 0) }, { "bind", { { "text", compact ? "sys.time" : "sys.datetime" } } },
                    { "style", { { "font", font }, { "text_color", "#9fb3c8" } } } };
        // a touch on it opens System > Date and time (#181) - not on that page itself
        if(page_id != "time" && page("time"))
            clock["on_click"] = json::array({ { { "action", "call" }, { "fn", "system.refresh" }, { "arg", "time" } },
                                              { { "action", "goto" }, { "screen", page_screen("time") }, { "anim", "slide_left" } } });
        children.push_back(std::move(clock));
        if(!apply_page.empty())
            children.push_back(json{ { "type", "button" }, { "align", "right_mid" }, { "text", sys_text("Apply") }, { "w", apply_w }, { "h", header_h - 6 },
                                     { "style", { { "bg_color", accent }, { "radius", 8 }, { "shadow_width", 0 } } }, { "style_label", { { "font", font + 2 } } },
                                     { "on_click", { { "action", "call" }, { "fn", "system.apply" }, { "arg", apply_page } } } });
        children.push_back(json{ { "type", "panel" }, { "__badge_slot", true }, { "align", "right_mid" }, { "x", -right_w }, { "w", sign_w }, { "h", header_h - 6 },
                                 { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "radius", 0 }, { "pad", 0 } } } });
        return json{
            { "type", "panel" }, { "x", 0 }, { "y", 0 }, { "w", "100%" }, { "h", header_h }, { "scrollable", false },
            { "style", { { "bg_color", bar }, { "radius", 0 }, { "border_width", 0 }, { "pad_left", col_x + margin }, { "pad_right", col_x + margin }, { "pad_top", 0 }, { "pad_bottom", 0 } } },
            { "children", children },
        };
    };

    std::vector<json> out;
    // with user management the whole of the system settings asks for a level ("users.system_level")
    const int level = users().system_level();

    // ---- menu
    {
        std::vector<json> items[kGroupCount];
        const int list_w = col_w - 2 * margin;
        const int tile_w = (list_w - gutter - gap) / 2;
        const int tile_h = compact ? 56 : large ? 80 : 66;
        for(const auto& p : pages_) {
            const std::string id = p->id();
            items[group_of(id)].push_back(json{
                { "type", "panel" }, { "w", tile_w }, { "h", tile_h }, { "scrollable", false }, { "flex", "column" }, { "flex_main", "center" },
                { "style", { { "bg_color", tile }, { "radius", 10 }, { "border_width", 0 }, { "pad_left", compact ? 10 : 14 }, { "pad_right", 6 }, { "pad_top", 4 }, { "pad_bottom", 4 }, { "pad_row", 2 } } },
                { "style_pressed", { { "bg_color", accent } } },
                { "on_click", json::array({
                    // what the page shows is read when it is opened (ports plugged in since startup ...)
                    { { "action", "call" }, { "fn", "system.refresh" }, { "arg", id } },
                    { { "action", "goto" }, { "screen", page_screen(id) }, { "anim", "slide_left" } } }) },
                { "children", json::array({
                    json{ { "type", "label" }, { "w", "100%" }, { "h", font + 8 }, { "long_mode", "dots" }, { "text", std::string(icon_of(id)) + "  " + sys_text(p->title()) },
                          { "style", { { "font", font + 2 }, { "text_color", text } } } },
                    json{ { "type", "label" }, { "w", "100%" }, { "h", font + 4 }, { "long_mode", "dots" }, { "bind", { { "text", tag_name(id, "summary") } } },
                          { "style", { { "font", font }, { "text_color", muted } } } },
                }) },
            });
        }
        // The groups that have pages, as tabs: a strip under the header that belongs to it, the
        // names as text, and a line under the one that is chosen. Pressing a name writes the
        // number of its group into sys.menu.tab.
        const int tabs_h = compact ? 46 : large ? 52 : 48, line_h = 3;
        json tabs = json::array(), marks = json::array();
        std::vector<int> used;
        for(int g = 0; g < kGroupCount; g++) if(!items[g].empty()) used.push_back(g);
        for(int g : used) {
            tabs.push_back(json{ { "type", "button" }, { "text", sys_text(kGroups[g].title) }, { "flex_grow", 1 }, { "h", tabs_h }, { "checkable", true },
                                 { "bind", { { "checked", { { "tag", "sys.menu.tab" }, { "eq", g } } } } },
                                 { "style", { { "bg_color", bar }, { "radius", 0 }, { "shadow_width", 0 }, { "text_color", muted } } },
                                 { "style_checked", { { "bg_color", bar }, { "text_color", "#ffffff" } } },
                                 { "style_label", { { "font", font + 2 } } } });
            marks.push_back(json{ { "type", "panel" }, { "flex_grow", 1 }, { "h", line_h }, { "scrollable", false }, { "clickable", false },
                                  { "bind", { { "bg_color", { { "tag", "sys.menu.tab" }, { "map", { { std::to_string(g), accent }, { "default", "#2b3848" } } } } } } },
                                  { "style", { { "radius", 0 }, { "border_width", 0 }, { "pad", 0 } } } });
        }
        auto strip = [&](int y, int h, json row) {
            return json{ { "type", "panel" }, { "x", 0 }, { "y", y }, { "w", "100%" }, { "h", h }, { "scrollable", false }, { "flex", "row" },
                         { "style", { { "bg_color", bar }, { "radius", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_left", col_x }, { "pad_right", col_x }, { "pad_column", 0 } } }, { "children", std::move(row) } };
        };
        json children = json::array({ header("System", "", ""), strip(header_h, tabs_h, tabs), strip(header_h + tabs_h, line_h, marks) });
        const int top = header_h + tabs_h + line_h + gap;
        for(int g : used)
            children.push_back(json{ { "type", "panel" }, { "x", col_x + margin }, { "y", top }, { "w", list_w }, { "h", height - top - margin },
                                     { "flex", "row_wrap" }, { "scrollbar", "auto" },
                                     { "bind", { { "visible", { { "tag", "sys.menu.tab" }, { "eq", g } } } } },
                                     { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "radius", 0 }, { "pad", 0 }, { "pad_right", gutter }, { "pad_row", gap }, { "pad_column", gap } } },
                                     { "children", items[g] } });
        out.push_back(json{ { "name", menu_screen() }, { "level", level }, { "scrollable", false }, { "style", { { "bg_color", bg }, { "pad", 0 } } }, { "children", children } });
    }

    // ---- one screen per page
    for(const auto& p : pages_) {
        const std::string id = p->id();
        json rows = json::array();
        auto it = fields_.find(id);
        std::vector<SettingField> fields = it != fields_.end() ? it->second : p->fields();
        json custom = p->custom_rows(compact, font);
        if(custom.is_array()) { rows = std::move(custom); fields.clear(); restyle(rows, true, compact, accent); }
        // The names of a page have one width - that of the longest - so that what is set starts at one
        // line down the page (a width for each name made the fields jump from row to row).
        int name_w = compact ? 130 : large ? 240 : 170;
        for(const SettingField& f : fields) name_w = std::max(name_w, label_width(sys_text(f.label), name_w, font, compact ? 190 : 280));
        for(const SettingField& f : fields) {
            const std::string tag = tag_name(id, f.key);
            json widget;
            switch(f.type) {
                case SettingField::Type::Text:
                    widget = json{ { "type", f.password ? "password_display" : "text_display" }, { "input", true }, { "flex_grow", 1 }, { "bind", tag },
                                   { "style", { { "font", font }, { "pad", 6 } } } };
                    break;
                case SettingField::Type::Number:
                    widget = json{ { "type", "numeric_display" }, { "input", true }, { "w", compact ? 110 : 150 }, { "decimals", f.decimals }, { "unit", sys_text(f.unit) },
                                   { "bind", tag }, { "style", { { "font", font }, { "pad", 6 } } } };
                    break;
                case SettingField::Type::Bool:
                    widget = json{ { "type", "switch" }, { "bind", tag } };
                    break;
                case SettingField::Type::Select: {
                    // (shown in the language of the system screens; the value is the place in the list, so apply() gets the English text)
                    json shown = json::array();
                    for(const std::string& o : f.options) shown.push_back(f.live_options ? o : sys_text(o));
                    widget = json{ { "type", "dropdown" }, { "options", shown }, { "flex_grow", 1 }, { "bind", tag }, { "style", { { "font", font } } } };
                    if(f.live_options) widget["bind"] = { { "value", tag }, { "options", tag + "__options" } };
                    break;
                }
                case SettingField::Type::Date:
                case SettingField::Type::Time:
                    // (rollers: a date or a time is chosen, not typed with "-" and ":" - #805)
                    widget = json{ { "type", "datetime_input" }, { "mode", f.type == SettingField::Type::Date ? "date" : "time" }, { "bind", tag } };
                    break;
                default:   // Info
                    widget = json{ { "type", "label" }, { "flex_grow", 1 }, { "long_mode", "wrap" }, { "bind", { { "text", tag } } },
                                   { "style", { { "font", font }, { "text_color", text } } } };
                    break;
            }
            // one setting, one tile: the name at the left, what it is at the right
            rows.push_back(json{
                { "type", "panel" }, { "w", "100%" }, { "h", "content" }, { "flex", "row" }, { "flex_cross", "center" }, { "scrollable", false },
                { "style", { { "bg_color", tile }, { "radius", 8 }, { "border_width", 0 }, { "pad", compact ? 6 : large ? 14 : 10 }, { "pad_left", compact ? 10 : large ? 18 : 14 }, { "pad_column", 8 } } },
                { "children", json::array({
                    json{ { "type", "label" }, { "text", sys_text(f.label) }, { "w", name_w }, { "long_mode", "wrap" }, { "style", { { "font", font }, { "text_color", text } } } },
                    widget,
                }) },
            });
        }
        // (what the page says is not in the list: see "the message" below)

        // the other buttons of the page: in a bar of their own at the bottom, not in what scrolls
        const std::vector<PageAction> extra = p->actions();
        const int footer_h = extra.empty() ? 0 : touch_h + 12;
        const int body_h = height - header_h - margin - (footer_h ? footer_h : margin);
        // (#729: the bar is one row - in German "Löschen" was off the screen at 480x320. When the names do not fit with the
        // usual room around them, the room gets smaller, then the text; measured with the font that draws them)
        int bar_pad = 16, bar_font = font + 2;
        if(!extra.empty()) {
            auto text_w = [&](const std::string& t, int size) {
                const json f = size;
                if(const lv_font_t* lf = lv_is_initialized() ? font_from_json(&f) : nullptr) {
                    lv_point_t sz;
                    lv_text_get_size(&sz, t.c_str(), lf, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                    return static_cast<int>(sz.x);
                }
                int w = 0;
                for(const char ch : t) { const unsigned char c = static_cast<unsigned char>(ch); if((c & 0xC0) != 0x80) w += c >= 0xE3 ? size : size * 6 / 10; }
                return w;
            };
            auto need = [&](int pad, int size) {
                int w = static_cast<int>(extra.size() - 1) * gap;
                for(const PageAction& a : extra) w += text_w(sys_text(a.text), size) + 2 * pad;
                return w;
            };
            const int room = width - 2 * (col_x + margin);
            if(need(bar_pad, bar_font) > room) bar_pad = 8;
            if(need(bar_pad, bar_font) > room) bar_font = font;
        }
        auto action_button = [&](const PageAction& a, int h) {
            // Red is for what cannot be undone; what confirms or saves has the colour of the project;
            // everything else is neutral. A button that cannot be pressed now has no colour at all.
            const bool go = a.kind == PageAction::Kind::Ok || a.kind == PageAction::Kind::Primary;
            const char* color = a.kind == PageAction::Kind::Danger ? "#c62828" : go ? accent.c_str() : "#3a4a5e";
            json b = json{ { "type", "button" }, { "text", sys_text(a.text) }, { "h", h },
                           { "style", { { "bg_color", color }, { "radius", 8 }, { "shadow_width", 0 }, { "pad_left", bar_pad }, { "pad_right", bar_pad } } },
                           { "style_disabled", { { "bg_color", "#2a323c" }, { "text_color", "#6f7c8a" } } },
                           { "style_label", { { "font", bar_font } } },
                           { "on_click", { { "action", "call" }, { "fn", "system.do" }, { "arg", id + ":" + a.command } } } };
            json bind = json::object();
            // (a key of the page, or - with a dot in it - the whole name of another tag)
            auto full = [&](const std::string& key) { return key.find('.') != std::string::npos ? key : tag_name(id, key); };
            if(!a.visible.empty()) bind["visible"] = full(a.visible);
            if(!a.enabled.empty()) bind["enabled"] = full(a.enabled);
            if(!bind.empty()) b["bind"] = bind;
            return b;
        };
        json children = json::array({
            header(p->title(), p->has_apply() ? id : "", id),             // "back" pops the history: menu, then the caller
            json{ { "type", "panel" }, { "x", col_x + margin }, { "y", header_h + margin }, { "w", col_w - 2 * margin }, { "h", body_h - (footer_h ? gap : 0) },
                  { "flex", "column" }, { "flex_cross", "start" }, { "scrollbar", "auto" },
                  // (pad_bottom, #729: the page's message lies over the end of the list - the last rows scroll up above it)
                  { "style", { { "bg_opa", 0 }, { "radius", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_right", gutter }, { "pad_row", gap }, { "pad_bottom", compact ? 56 : 64 } } },
                  { "children", rows } },
        });
        if(footer_h) {
            json buttons = json::array();
            auto spacer = [] { return json{ { "type", "panel" }, { "flex_grow", 1 }, { "h", 1 }, { "scrollable", false }, { "clickable", false }, { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 } } } }; };
            bool apart = false;
            for(const PageAction& a : extra) {
                // (a finger that goes for "Save" must not land on "Delete": the rest of the bar is between them)
                if(a.kind == PageAction::Kind::Danger && !apart && !buttons.empty()) { buttons.push_back(spacer()); apart = true; }
                buttons.push_back(action_button(a, touch_h));
            }
            children.push_back(json{ { "type", "panel" }, { "x", 0 }, { "y", height - footer_h }, { "w", "100%" }, { "h", footer_h }, { "scrollable", false },
                                     { "flex", "row" }, { "flex_cross", "center" },
                                     { "style", { { "bg_color", bar }, { "radius", 0 }, { "border_width", 0 }, { "pad_left", col_x + margin }, { "pad_right", col_x + margin }, { "pad_top", 0 }, { "pad_bottom", 0 }, { "pad_column", gap } } },
                                     { "children", buttons } });
        }
        // The message of the page ("Writing the backup ...", "Saved.", what went wrong): a strip over
        // the bar at the bottom, where it is seen whatever the list is scrolled to - at the end of
        // the list it was out of sight on a small screen. Plain when it is news, in the colour of a
        // warning when something went wrong. A touch puts it away.
        {
            // (tinted, as alerts are elsewhere: the colour says at a glance which of the three it is, the words say what)
            const std::string kind = tag_name(id, "status_kind");
            auto by_kind = [&](const char* ok, const char* problem, const char* busy) {
                return json{ { "tag", kind }, { "map", { { "1", ok }, { "2", problem }, { "3", busy }, { "default", ok } } } };
            };
            json texts = json::array({ json{ { "type", "label" }, { "w", "100%" }, { "long_mode", "wrap" }, { "clickable", false },
                                             { "bind", { { "text", tag_name(id, "status") }, { "text_color", by_kind("#8fd9b0", "#ffda6a", "#9ec5fe") } } },
                                             { "style", { { "font", font }, { "text_color", "#8fd9b0" } } } } });
            children.push_back(json{ { "type", "panel" }, { "align", "bottom_mid" }, { "y", -(footer_h + (footer_h ? 4 : margin)) }, { "w", col_w - 2 * margin }, { "h", "content" },
                                     { "flex", "column" }, { "scrollable", false },
                                     { "bind", { { "visible", tag_name(id, "status_on") }, { "bg_color", by_kind("#12372a", "#3d3208", "#0d2f52") },
                                                 { "border_color", by_kind("#1f7a4d", "#997404", "#1c5fa8") } } },
                                     { "on_click", { { "action", "call" }, { "fn", "system.do" }, { "arg", id + ":status_dismiss" } } },
                                     { "style", { { "bg_color", "#12372a" }, { "radius", 8 }, { "border_width", 1 }, { "border_color", "#1f7a4d" }, { "pad", compact ? 8 : 10 }, { "shadow_width", 12 }, { "shadow_opa", 80 } } },
                                     { "children", texts } });
        }
        // the questions of the page: over the top of the list, not part of it
        for(const PageDialog& d : p->dialogs()) {
            // behind it the page is dimmed and takes no touch: the question is answered first
            children.push_back(json{ { "type", "panel" }, { "x", 0 }, { "y", 0 }, { "w", "100%" }, { "h", "100%" }, { "scrollable", false }, { "clickable", true },
                                     { "bind", { { "visible", tag_name(id, d.visible) } } },
                                     { "style", { { "bg_color", "#000000" }, { "bg_opa", 60 }, { "radius", 0 }, { "border_width", 0 }, { "pad", 0 } } } });
            children.push_back(json{ { "type", "panel" }, { "align", "center" }, { "w", std::min(col_w - 2 * margin, 640) }, { "h", "content" },
                                     { "flex", "column" }, { "scrollable", false },
                                     { "bind", { { "visible", tag_name(id, d.visible) } } },
                                     { "style", { { "bg_color", d.warning ? "#4a3a10" : "#4a1c1c" }, { "radius", 10 }, { "border_width", 2 }, { "border_color", d.warning ? "#ffb300" : "#e53935" },
                                                  { "pad", compact ? 10 : 14 }, { "pad_row", compact ? 8 : 12 } } },
                                     { "children", json::array({
                                         // (the text scrolls when it does not fit: the buttons stay on the screen - 480x320)
                                         json{ { "type", "panel" }, { "w", "100%" }, { "h", "content" }, { "scrollable", true },
                                               { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 }, { "radius", 0 },
                                                            { "max_height", std::max(60, height - 2 * margin - touch_h - 2 * (compact ? 10 : 14) - (compact ? 8 : 12) - 8) } } },
                                               { "children", json::array({ json{ { "type", "label" }, { "w", "100%" }, { "long_mode", "wrap" }, { "bind", { { "text", tag_name(id, d.text) } } },
                                                   { "style", { { "font", font }, { "text_color", "#ffffff" } } } } }) } },
                                         json{ { "type", "panel" }, { "w", "100%" }, { "h", "content" }, { "flex", "row" }, { "scrollable", false },
                                               { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_column", gap } } },
                                               // "no" at the left, "yes" at the far right: not next to each other
                                               { "children", json::array({ action_button(d.no, touch_h),
                                                   json{ { "type", "panel" }, { "flex_grow", 1 }, { "h", 1 }, { "scrollable", false }, { "clickable", false }, { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 } } } },
                                                   action_button(d.yes, touch_h) }) } },
                                     }) } });
        }
        children.push_back(json{ { "type", "keyboard" }, { "align", "bottom_mid" }, { "w", "100%" }, { "h", kb_h },
                                 { "style", { { "pad", kb_pad }, { "pad_gap", kb_gap } } }, { "style_items", { { "font", 18 } } } });
        out.push_back(json{ { "name", page_screen(id) }, { "level", level }, { "scrollable", false }, { "style", { { "bg_color", bg }, { "pad", 0 } } }, { "children", children } });
    }
    if(light_) for(json& scr : out) system_light_palette(scr);
    return out;
}

} // namespace hml
