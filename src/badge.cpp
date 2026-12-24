#include "badge.hpp"
#include <algorithm>
#include <set>
#include "util.hpp"

namespace hml {
namespace {
struct Source {
    std::vector<BadgeLine> lines;
    std::set<std::string> problems;
};
Source s_src[2];
enum class Tap { None, Folded, Opened };
Tap s_tap = Tap::None;                    // what the person did last (None: nothing since something new went wrong)
bool s_fresh = false;                     // something new went wrong while one of the runtime's own screens was shown
uint32_t s_folded_at = 0, s_now = 0;
uint32_t s_own_open_at = 0;               // since when the lines are open on one of the runtime's own screens
bool s_own_open = false;
uint32_t s_proj_open_at = 0;              // since when the lines are open on a screen of the project
bool s_proj_open = false;
uint32_t s_reopen_ms = kBadgeReopenMin * 60000;
lv_obj_t* s_lines = nullptr;              // on the top layer: the lines
lv_obj_t* s_corner = nullptr;             // on the top layer: the symbol
std::vector<lv_obj_t*> s_slots;           // the places in the headers of the runtime's own screens, and "comm_badge" widgets
std::set<lv_obj_t*> s_widget_slots;       // ... which of them are "comm_badge" widgets (the lines open under the widget)
bool s_open = false;                      // the lines are shown now
bool s_hold = false;                      // an on-screen keyboard is open: the badge steps aside (badge_hold)
lv_timer_t* s_timer = nullptr;

void render();

lv_color_t colour(BadgeSource from)
{
    // (#730: white on the red is 5.0 : 1 - it was 3.7 on the lighter red; the orange keeps its colour and gets dark text)
    return from == BadgeSource::Comm ? lv_palette_darken(LV_PALETTE_RED, 2) : lv_palette_darken(LV_PALETTE_ORANGE, 3);
}
lv_color_t text_colour(BadgeSource from)
{
    return from == BadgeSource::Comm ? lv_color_white() : lv_color_hex(0x101010);       // (6.2 : 1 on the orange; white was 3.1)
}

void on_lines_tap(lv_event_t*)
{
    s_tap = Tap::Folded;
    s_fresh = false;
    s_folded_at = s_now;
    render();
}

void on_symbol_tap(lv_event_t*)
{
    // (the symbol in a header stays while the lines are open under it: a tap on it puts them away, as one on them)
    if(s_open) { on_lines_tap(nullptr); return; }
    s_tap = Tap::Opened;
    s_fresh = false;
    render();
}

void on_delete(lv_event_t* e)                  // (the top layer was emptied: Ui::unload_all, a test)
{
    if(lv_event_get_target_obj(e) == s_lines) s_lines = nullptr;
    if(lv_event_get_target_obj(e) == s_corner) s_corner = nullptr;
}

int32_t s_reach = 0;                      // how far around the lines a touch is still theirs (a line under 40 px)
void on_reach(lv_event_t* e) { lv_event_set_ext_draw_size(e, s_reach); }

void on_slot_delete(lv_event_t* e)
{
    s_slots.erase(std::remove(s_slots.begin(), s_slots.end(), lv_event_get_target_obj(e)), s_slots.end());
    s_widget_slots.erase(lv_event_get_target_obj(e));
}

// What is touched: nothing of the theme, no scrolling, a little lighter while it is pressed.
lv_obj_t* touch_area(lv_obj_t* parent, lv_event_cb_t on_tap)
{
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, true);
    lv_obj_set_style_opa(o, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_add_event_cb(o, on_tap, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(o, on_delete, LV_EVENT_DELETE, nullptr);
    return o;
}

// A line or the sign of the symbol. A line takes the tap itself (`touched`): the lines are as wide as their texts, and
// the room beside a shorter one belongs to what is under it - all lines were one touch area as wide as the widest
// (review 5 U6). The tap goes on to the lines' own handler.
lv_obj_t* pill(lv_obj_t* parent, int32_t pad_hor, bool touched = false)
{
    lv_obj_t* l = lv_label_create(parent);
    lv_obj_set_clickable(l, touched);
    if(touched) {
        lv_obj_set_event_bubble(l, true);
        lv_obj_set_style_opa(l, LV_OPA_70, LV_STATE_PRESSED);
    }
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_set_style_pad_hor(l, pad_hor, 0);
    lv_obj_set_style_pad_ver(l, 4, 0);
    lv_obj_set_style_radius(l, 4, 0);
    return l;
}

// The symbol: an area for a finger (the whole place in a header; 44 px in the corner of a small display, else 48)
// with the sign drawn small in it.
lv_obj_t* symbol(lv_obj_t* parent, bool in_slot)
{
    lv_obj_t* o = touch_area(parent, on_symbol_tap);
    if(in_slot) lv_obj_set_size(o, lv_pct(100), lv_pct(100));
    else {
        const int32_t side = lv_display_get_horizontal_resolution(lv_obj_get_display(parent)) < 600 ? 44 : 48;
        lv_obj_set_size(o, side, side);
        lv_obj_align(o, LV_ALIGN_TOP_RIGHT, 0, 0);
    }
    lv_obj_t* l = pill(o, 6);
    if(in_slot) lv_obj_center(l);
    else lv_obj_align(l, LV_ALIGN_TOP_RIGHT, -4, 4);          // (where the lines are when they are open)
    return o;
}

void set_symbol(lv_obj_t* o, size_t problems, bool red)
{
    lv_obj_t* l = lv_obj_get_child(o, 0);
    const std::string text = problems > 1 ? vformat(LV_SYMBOL_WARNING " %d", static_cast<int>(problems)) : std::string(LV_SYMBOL_WARNING);
    if(text != lv_label_get_text(l)) lv_label_set_text(l, text.c_str());
    lv_obj_set_style_bg_color(l, colour(red ? BadgeSource::Comm : BadgeSource::Write), 0);
    lv_obj_set_style_text_color(l, text_colour(red ? BadgeSource::Comm : BadgeSource::Write), 0);
}

// Something of the top layer over a "comm_badge" widget - a popup (its backdrop), the procedure of an alarm, a dialog
// of a recipe table: the symbol in the widget would be under it, unseen and out of reach (review #722). A short message
// (a flash band, a note) takes no tap and goes by itself: it is no cover, or the lines would jump to the corner (#969).
bool covered(lv_obj_t* slot)
{
    lv_area_t a;
    lv_obj_get_coords(slot, &a);
    lv_obj_t* top = lv_layer_top();
    lv_obj_update_layout(top);                                   // (a popup just opened: its size)
    for(uint32_t i = 0; i < lv_obj_get_child_count(top); i++) {
        lv_obj_t* o = lv_obj_get_child(top, static_cast<int32_t>(i));
        if(o == s_lines || o == s_corner || lv_obj_is_hidden(o) || !lv_obj_is_clickable(o)) continue;
        lv_area_t b;
        lv_obj_get_coords(o, &b);
        if(a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2) return true;
    }
    return false;
}

// What is seen of a "comm_badge" widget (in its panels and on the display) has room for the symbol: one of 56 x 12 px, or
// one that lies mostly outside its panel, showed a strip of it (#969).
bool room_for_symbol(lv_obj_t* slot)
{
    constexpr int32_t kSide = 24;
    lv_area_t a;
    lv_obj_get_coords(slot, &a);
    return lv_obj_area_is_visible(slot, &a) && lv_area_get_width(&a) >= kSide && lv_area_get_height(&a) >= kSide;
}

// The place of the screen that is shown (one of the runtime's own), or nullptr.
lv_obj_t* slot_shown()
{
    lv_obj_t* scr = lv_screen_active();
    for(lv_obj_t* s : s_slots) {
        if(lv_obj_get_screen(s) != scr) continue;
        // (a "comm_badge" widget hidden - by a "visible" bind, in a hidden panel - or scrolled out of sight is no place:
        // the sign goes to the corner then; it must be seen)
        // ... nor one under a popup or another window of the top layer
        if(s_widget_slots.count(s) && (!lv_obj_is_visible(s) || !room_for_symbol(s) || covered(s))) continue;
        return s;
    }
    return nullptr;
}

void to_front(lv_obj_t* o)
{
    if(o && lv_obj_get_index(o) != static_cast<int32_t>(lv_obj_get_child_count(lv_obj_get_parent(o))) - 1) lv_obj_move_foreground(o);
}

void render()
{
    struct Shown { std::string text; BadgeSource from; };
    std::vector<Shown> shown;
    size_t problems = 0;
    bool any = false;
    for(int i = 0; i < 2; i++) {
        const Source& s = s_src[i];
        any = any || !s.lines.empty();
        problems += s.problems.size();
        for(const BadgeLine& l : s.lines) {
            const std::string& t = s_tap == Tap::Opened ? l.text : l.quiet;
            if(!t.empty()) shown.push_back({ t, static_cast<BadgeSource>(i) });
        }
    }
    const bool red = !s_src[0].lines.empty();
    lv_obj_t* slot = slot_shown();
    if(!slot) s_fresh = false;                                   // (it was seen open on the project's screen)
    s_open = any && !shown.empty() && s_tap != Tap::Folded && (s_tap == Tap::Opened || !slot || s_fresh);
    if(!(s_open && slot) || s_hold) s_own_open = false;      // (held by a keyboard: not seen, the time starts when it closes)
    else if(!s_own_open) { s_own_open = true; s_own_open_at = s_now; }
    if(!(s_open && !slot) || s_hold) s_proj_open = false;   // (held by a keyboard: not seen, the time starts when it closes)
    else if(!s_proj_open) { s_proj_open = true; s_proj_open_at = s_now; }

    // the symbol in the headers: there while there is something to say
    for(lv_obj_t* s : s_slots) {
        lv_obj_t* o = lv_obj_get_child_count(s) ? lv_obj_get_child(s, 0) : nullptr;
        if(!any) { if(o) lv_obj_delete(o); continue; }
        if(!o) o = symbol(s, true);
        set_symbol(o, problems, red);
    }
    // the symbol in the corner: folded, on a screen without a place of its own
    if(any && !s_open && !slot && !s_hold) {   // (held: nothing covers the band of a keyboard)
        if(!s_corner) s_corner = symbol(lv_layer_top(), false);
        set_symbol(s_corner, problems, red);
        to_front(s_corner);
    }
    else if(s_corner) { lv_obj_delete(s_corner); s_corner = nullptr; }
    // the lines
    if(!s_open || s_hold) {
        if(s_lines) { lv_obj_delete(s_lines); s_lines = nullptr; }
        return;
    }
    lv_display_t* disp = lv_obj_get_display(lv_layer_top());
    if(!s_lines) {
        s_lines = touch_area(lv_layer_top(), on_lines_tap);
        lv_obj_set_clickable(s_lines, false);                    // (its lines are touched, not the room between and beside them)
        lv_obj_set_overflow_visible(s_lines, true);              // (... and what a line takes around it for a finger: LVGL asks the children only within this)
        lv_obj_add_event_cb(s_lines, on_reach, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
        lv_obj_set_size(s_lines, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(s_lines, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(s_lines, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_row(s_lines, 4, 0);
    }
    while(lv_obj_get_child_count(s_lines) > shown.size()) lv_obj_delete(lv_obj_get_child(s_lines, -1));
    while(lv_obj_get_child_count(s_lines) < shown.size()) pill(s_lines, 8, true);
    // Each as wide as its text, on one line - at most 60 % of the display: a longer one (two writes with their reasons)
    // goes on on a second line, and what is longer still is cut with dots.
    const int32_t most = lv_display_get_horizontal_resolution(disp) * 60 / 100;
    for(size_t i = 0; i < shown.size(); i++) {
        lv_obj_t* l = lv_obj_get_child(s_lines, static_cast<int32_t>(i));
        const lv_font_t* font = lv_obj_get_style_text_font(l, LV_PART_MAIN);
        lv_point_t size;
        lv_text_get_size(&size, shown[i].text.c_str(), font, lv_obj_get_style_text_letter_space(l, LV_PART_MAIN), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        const int32_t w = size.x + 2 * 8, line = lv_font_get_line_height(font);
        lv_label_set_long_mode(l, w > most ? LV_LABEL_LONG_MODE_DOTS : LV_LABEL_LONG_MODE_CLIP);
        lv_obj_set_size(l, std::min(w, most), (w > most ? 2 * line + lv_obj_get_style_text_line_space(l, LV_PART_MAIN) : line) + 2 * 4);
        lv_obj_set_style_bg_color(l, colour(shown[i].from), 0);
        lv_obj_set_style_text_color(l, text_colour(shown[i].from), 0);
        lv_label_set_text(l, shown[i].text.c_str());
    }
    // (a finger: 40 px at least - what a line lacks is taken around it; between two lines the nearer one takes the tap)
    lv_obj_update_layout(s_lines);
    int32_t around = 0;
    for(size_t i = 0; i < shown.size(); i++) {
        lv_obj_t* l = lv_obj_get_child(s_lines, static_cast<int32_t>(i));
        const int32_t h = lv_obj_get_height(l);
        const int32_t more = h < 40 ? (40 - h + 1) / 2 : 0;
        lv_obj_set_ext_click_area(l, more);
        if(i == 0) around = more;
        if(i == 0 || more > s_reach) s_reach = more;
    }
    lv_obj_refresh_ext_draw_size(s_lines);                       // (on_reach: a touch that far around the lines is looked at by them)
    if(slot && s_widget_slots.count(slot)) {
        // a "comm_badge" widget: under it, their right edge at its right edge - above it when they would go below the display
        lv_obj_update_layout(lv_obj_get_screen(slot));
        lv_area_t s;
        lv_obj_get_coords(slot, &s);
        const int32_t dw = lv_display_get_horizontal_resolution(disp), dh = lv_display_get_vertical_resolution(disp);
        const int32_t h = lv_obj_get_height(s_lines), w = lv_obj_get_width(s_lines);
        const int32_t gap = std::max<int32_t>(4, around);
        int32_t y = s.y2 + 1 + gap;
        if(y + h > dh) y = s.y1 - gap - h >= 0 ? s.y1 - gap - h : std::max<int32_t>(0, dh - h);     // (no room at either side: on the display all the same, #969)
        const int32_t right = std::clamp<int32_t>(s.x2, w - 1, dw - 1);
        lv_obj_align(s_lines, LV_ALIGN_TOP_LEFT, right - w + 1, y);
    }
    else if(slot) {
        // under the header of the screen, at the right end of what is in it (what takes the tap ends under the header too)
        lv_obj_t* header = lv_obj_get_parent(slot);
        lv_obj_update_layout(lv_obj_get_screen(slot));
        lv_area_t a, s;
        lv_obj_get_content_coords(header, &a);
        lv_obj_get_coords(header, &s);
        lv_obj_align(s_lines, LV_ALIGN_TOP_RIGHT, -(lv_display_get_horizontal_resolution(disp) - 1 - a.x2), s.y2 + 1 + std::max<int32_t>(4, around));
    }
    else lv_obj_align(s_lines, LV_ALIGN_TOP_RIGHT, -4, 4);
    to_front(s_lines);
}
} // namespace

void badge_set(BadgeSource from, std::vector<BadgeLine> lines, const std::vector<std::string>& problems, uint32_t now_ms)
{
    Source& s = s_src[static_cast<int>(from)];
    std::set<std::string> now(problems.begin(), problems.end());
    bool fresh = false;
    for(const std::string& p : now) fresh = fresh || !s.problems.count(p);
    s.lines = std::move(lines);
    s.problems = std::move(now);
    s_now = now_ms;
    if(fresh) {                                                  // something new: it is said again
        s_tap = Tap::None;
        s_fresh = slot_shown() != nullptr;
        s_own_open = false;                                      // (... for its whole time)
        s_proj_open = false;
    }
    if(s_src[0].lines.empty() && s_src[1].lines.empty()) { s_tap = Tap::None; s_fresh = false; }
    render();
}

void badge_configure(const json* reopen_min)
{
    const double min = reopen_min && reopen_min->is_number() ? std::clamp(reopen_min->get<double>(), 0.0, 1440.0) : kBadgeReopenMin;
    s_reopen_ms = static_cast<uint32_t>(min * 60000.0);
}

void badge_poll(uint32_t now_ms)
{
    s_now = now_ms;
    if(s_tap == Tap::Folded && s_reopen_ms && now_ms - s_folded_at >= s_reopen_ms) s_tap = Tap::None;
    // On the runtime's own screens the lines lie over the page a person works on (System > Tags: the value, the "x" of
    // the form, part of the entry field): they fold by themselves after a few seconds - the symbol in the header goes
    // on saying that something is wrong, and a tap on it shows the lines again. They stayed until tapped (review 5 U6).
    if(s_own_open && now_ms - s_own_open_at >= kBadgeOwnScreenMs) {
        s_fresh = false;
        if(s_tap == Tap::Opened) s_tap = Tap::None;
    }
    // On a screen of the project: folded as by a tap (the corner symbol stays; it opens again when something new goes
    // wrong, or after comm_warning_reopen_min) - open, the lines took the tap meant for a button under them (#722).
    if(s_proj_open && now_ms - s_proj_open_at >= kBadgeProjectScreenMs) {
        s_tap = Tap::Folded;
        s_fresh = false;
        s_folded_at = now_ms;
        s_proj_open = false;
    }
    render();
}

void badge_hold(bool hold)
{
    if(s_hold == hold) return;
    s_hold = hold;
    render();
}

void badge_start()
{
    if(!s_timer) s_timer = lv_timer_create([](lv_timer_t*) { badge_poll(millis()); }, 100, nullptr);
}

void badge_slot(lv_obj_t* slot, bool header)
{
    if(!header) s_widget_slots.insert(slot);
    lv_obj_set_clickable(slot, false);
    lv_obj_set_scrollable(slot, false);
    s_slots.push_back(slot);
    lv_obj_add_event_cb(slot, on_slot_delete, LV_EVENT_DELETE, nullptr);
    render();
}

void badge_reset()
{
    for(Source& s : s_src) { s.lines.clear(); s.problems.clear(); }
    s_tap = Tap::None;
    s_fresh = false;
    s_own_open = false;
    s_proj_open = false;
    s_reopen_ms = kBadgeReopenMin * 60000;
    s_hold = false;
    render();
}

lv_obj_t* badge_lines() { return s_lines; }

lv_obj_t* badge_symbol()
{
    if(s_corner) return s_corner;
    lv_obj_t* slot = slot_shown();
    return slot && lv_obj_get_child_count(slot) ? lv_obj_get_child(slot, 0) : nullptr;
}

} // namespace hml
