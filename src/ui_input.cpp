// UI loader, text fields: the marks on a text area, the edit session of a data display (tap, select all, replace),
// what is a tap and what is a slide, the note beside a field, and the on-screen keyboard - its layouts, the colours
// of its keys, its size and where it opens so that the field stays in sight.
// (The parts of the UI loader: see ui_internal.hpp.)
#include "ui_internal.hpp"
#include "badge.hpp"
#include "src/draw/lv_draw_private.h"       // the area of a draw task (the two "OK" cells of the number pad are one key)
#include "src/core/lv_obj_event_private.h"   // lv_hit_test_info_t (the shade around the keyboard)
#include "src/widgets/buttonmatrix/lv_buttonmatrix_private.h"   // the areas of the keys (the two "OK" cells)
#include <cctype>

namespace hml {
inline namespace ui_detail {

namespace {

// A pointer (touch / mouse) focuses an object the moment it is pressed, before LVGL knows whether
// the gesture is a tap or a scroll. For pointers we therefore act on CLICKED (released without
// scrolling) instead of FOCUSED; keypads / encoders have no CLICKED, so FOCUSED stays for them.
bool focus_comes_from_pointer()
{
    lv_indev_t* indev = lv_indev_active();
    return indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER;
}

// ---- data display edit session (see Ui::Impl::on_widget_focus and friends) ----
// Marks on the textarea: tap pending, editing, replace (whole text selected, the next insert replaces).
void select_all(lv_obj_t* ta)
{
    lv_textarea_set_cursor_pos(ta, LV_TEXTAREA_CURSOR_LAST);
    uint32_t len = lv_textarea_get_cursor_pos(ta);             // characters, not bytes
    lv_obj_t* label = lv_textarea_get_label(ta);
    lv_label_set_text_selection_start(label, 0);
    lv_label_set_text_selection_end(label, len);
    set_mark(ta, MARK_EDITING | MARK_REPLACE, true);
}

void clear_selection(lv_obj_t* ta)
{
    lv_obj_t* label = lv_textarea_get_label(ta);
    lv_label_set_text_selection_start(label, LV_DRAW_LABEL_NO_TXT_SEL);
    lv_label_set_text_selection_end(label, LV_DRAW_LABEL_NO_TXT_SEL);
    set_mark(ta, MARK_REPLACE, false);
}

// LVGL keeps the pressed object until the finger is lifted (PRESS_LOCK), so CLICKED also arrives
// when the finger slid before release: off the object, or along it on a screen that does not
// scroll. Only a release on the object without sliding more than the scroll limit is a tap.
struct PressTrack { lv_obj_t* obj = nullptr; lv_point_t start{}; int32_t moved = 0; };
PressTrack g_press;
constexpr int32_t kTapSlop = 10;   // px, same as LVGL's default scroll limit

bool is_tap(lv_obj_t* obj)
{
    lv_indev_t* indev = lv_indev_active();
    if(!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) return true;   // keypad / programmatic
    if(g_press.obj == obj && g_press.moved > kTapSlop) return false;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    return p.x >= a.x1 && p.x <= a.x2 && p.y >= a.y1 && p.y <= a.y2;
}

static lv_timer_t* s_note_timer = nullptr;
static bool s_note_error = false;                 // (a refusal outlives the keyboard closing)

// The key that ends typing is written out - "OK" takes what was typed (LV_EVENT_READY); a check
// mark had to be learnt. (Putting the keyboard away without writing is the close button of the
// band above the keys.) The word is in the language of the system screens; the layouts are ours
// for that (LVGL's own have icons there).
char s_kb_done[24] = "OK", s_kb_clear[24] = "Clear";
char s_kb_decimal[2] = ".";         // the decimal key of the number pad: "." or "," ("locale" of project.json)
bool s_kb_accents = false;          // the font of the project has the letters with accents: the keyboard offers them
#define HML_KB_BTN(w) (LV_BUTTONMATRIX_CTRL_POPOVER | (w))
#define HML_KB_SHIFT "\xE2\x87\xA7"                    /* the shift key of the letter layouts: "⇧" (drawn as an arrow, kb_draw) */
const char* const kKbMapUpper[] = {
    "1#", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", LV_SYMBOL_BACKSPACE, "\n",
    HML_KB_SHIFT, "A", "S", "D", "F", "G", "H", "J", "K", "L", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
    LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, s_kb_done, "",
};
const char* const kKbMapLower[] = {
    "1#", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", LV_SYMBOL_BACKSPACE, "\n",
    HML_KB_SHIFT, "a", "s", "d", "f", "g", "h", "j", "k", "l", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "z", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n",
    LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, s_kb_done, "",
};
const int kKbCtrlLower[] = {
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 5, HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), LV_BUTTONMATRIX_CTRL_CHECKED | 7,
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 6, HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), LV_BUTTONMATRIX_CTRL_CHECKED | 7,
    LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1),
    LV_BUTTONMATRIX_CTRL_CHECKED | 3, 6, LV_BUTTONMATRIX_CTRL_CHECKED | 3, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 3,
};
const char* const kKbMapSpecial[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "abc", "+", "&", "/", "*", "=", "%", "!", "?", "#", "<", ">", "\n",
    "\\", "@", "$", "(", ")", "{", "}", "[", "]", ";", "\"", "'", "\n",
    LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, s_kb_done, "",
};
const int kKbCtrlSpecial[] = {
    HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | 2,
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2, HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1),
    HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1),
    LV_BUTTONMATRIX_CTRL_CHECKED | 3, 6, LV_BUTTONMATRIX_CTRL_CHECKED | 3, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 3,
};
// The number pad: four keys in every row. LVGL takes the gaps between the keys of a row off its
// width before it shares it out, so rows with another number of keys do not line up (five keys in
// the last row put its columns a few pixels off). At the right, from what is used most while
// typing to what ends it: backspace, clear, OK - OK in the corner, two rows high. No cursor keys: a
// number is short, and "Clear" starts it again.
// The letters with accents of the languages of Western Europe (German, French, Spanish,
// Portuguese, Italian, the Nordic languages): two more layouts, small and capital, behind the key
// "äé" of the letter layouts. The key is there only when the font of the project has these
// letters (the built-in font has not: the keys would be empty boxes).
#define HML_KB_ACCENTS "\xC3\xA4\xC3\xA9"          /* "äé" */
#define HML_KB_ACCENTS_UP "\xC3\x84\xC3\x89"       /* "ÄÉ" */
const char* const kKbMapAccLower[] = {
    "1#", "ä", "ö", "ü", "ß", "à", "á", "â", "ã", "å", "æ", LV_SYMBOL_BACKSPACE, "\n",
    HML_KB_SHIFT, "ç", "è", "é", "ê", "ë", "ì", "í", "î", "ï", LV_SYMBOL_NEW_LINE, "\n",
    "ñ", "ò", "ó", "ô", "õ", "ø", "œ", "ù", "ú", "û", "ý", "€", "\n",
    "abc", LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, s_kb_done, "",
};
const char* const kKbMapAccUpper[] = {
    "1#", "Ä", "Ö", "Ü", "ß", "À", "Á", "Â", "Ã", "Å", "Æ", LV_SYMBOL_BACKSPACE, "\n",
    HML_KB_SHIFT, "Ç", "È", "É", "Ê", "Ë", "Ì", "Í", "Î", "Ï", LV_SYMBOL_NEW_LINE, "\n",
    "Ñ", "Ò", "Ó", "Ô", "Õ", "Ø", "Œ", "Ù", "Ú", "Û", "Ý", "¿", "\n",
    "abc", LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, s_kb_done, "",
};
// (the letter layouts again, with the key "äé" beside "abc")
const char* const kKbMapLowerAcc[] = {
    "1#", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", LV_SYMBOL_BACKSPACE, "\n",
    HML_KB_SHIFT, "a", "s", "d", "f", "g", "h", "j", "k", "l", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "z", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n",
    HML_KB_ACCENTS, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, s_kb_done, "",
};
const char* const kKbMapUpperAcc[] = {
    "1#", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", LV_SYMBOL_BACKSPACE, "\n",
    HML_KB_SHIFT, "A", "S", "D", "F", "G", "H", "J", "K", "L", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
    HML_KB_ACCENTS_UP, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, s_kb_done, "",
};
// rows 1 to 3 as in the letter layouts (all of row 3 are letters here); row 4 has one key more
const int kKbCtrlAcc[] = {
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 5, HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), LV_BUTTONMATRIX_CTRL_CHECKED | 7,
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 6, HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), LV_BUTTONMATRIX_CTRL_CHECKED | 7,
    HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1),
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 3, LV_BUTTONMATRIX_CTRL_CHECKED | 3, 6, LV_BUTTONMATRIX_CTRL_CHECKED | 3, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 3,
};
const int kKbCtrlLowerAcc[] = {
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 5, HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), HML_KB_BTN(4), LV_BUTTONMATRIX_CTRL_CHECKED | 7,
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 6, HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), HML_KB_BTN(3), LV_BUTTONMATRIX_CTRL_CHECKED | 7,
    LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1), LV_BUTTONMATRIX_CTRL_CHECKED | HML_KB_BTN(1),
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 3, LV_BUTTONMATRIX_CTRL_CHECKED | 3, 6, LV_BUTTONMATRIX_CTRL_CHECKED | 3, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 3,
};
const char* const kKbMapNumber[] = {
    "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
    "4", "5", "6", s_kb_clear, "\n",
    "7", "8", "9", s_kb_done, "\n",
    "+/-", "0", s_kb_decimal, s_kb_done, "",
};
const int kKbCtrlNumber[] = {
    1, 1, 1, 2,
    1, 1, 1, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
    1, 1, 1, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2,    // (the two "OK" cells are drawn as one key, see kb_draw)
    1, 1, 1, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
};
#undef HML_KB_BTN

template <size_t N>
const lv_buttonmatrix_ctrl_t* ctrl_table(const int (&src)[N])
{
    // LVGL keeps the pointer: must stay alive. One table for each source (two layouts with the
    // same number of keys must not share one).
    static std::map<const int*, std::vector<lv_buttonmatrix_ctrl_t>> tables;
    std::vector<lv_buttonmatrix_ctrl_t>& table = tables[src];
    if(table.empty()) for(size_t i = 0; i < N; i++) table.push_back(static_cast<lv_buttonmatrix_ctrl_t>(src[i]));
    return table.data();
}

// A switch or a checkbox changes on a tap - not when the finger slid over it. In a list that
// scrolls, a slide that is too short to scroll it (seen on the 3.5" panel: 14 px) ended as a
// press on what was under the finger, and a switch that acts at once ("Receive projects")
// turned. A finger that has moved more than this since it came down gives the press up.
constexpr int32_t kTapSlip = 8;
lv_point_t s_tap_from{};

// What a key of the keyboard is, for its colour.
enum class KbKey { Letter, Control, Clear, Done };
KbKey kb_key(const char* txt)
{
    if(!txt) return KbKey::Letter;
    if(txt == s_kb_done || std::strcmp(txt, s_kb_done) == 0) return KbKey::Done;
    if(txt == s_kb_clear || std::strcmp(txt, s_kb_clear) == 0) return KbKey::Clear;
    // backspace, new line, the arrows (symbols of the icon font) and the keys that change the layout
    if(static_cast<unsigned char>(txt[0]) == 0xEF || !std::strcmp(txt, "1#") || !std::strcmp(txt, "abc") || !std::strcmp(txt, HML_KB_SHIFT) ||
       !std::strcmp(txt, HML_KB_ACCENTS) || !std::strcmp(txt, HML_KB_ACCENTS_UP)) return KbKey::Control;
    return KbKey::Letter;
}

// The shift key, as on a phone: one tap gives one capital, a second tap within 400 ms locks the capitals, a tap on the
// lock (or a later one) gives the small letters back. Off is the small layout, Once and Lock the capitals - the
// layout (TEXT_LOWER / TEXT_UPPER, on the accents layouts USER_1 / USER_2) is what the person sees, the state follows it.
enum class Shift { Off, Once, Lock };
constexpr uint32_t kShiftDoubleTapMs = 400;
struct ShiftState { Shift mode = Shift::Off; uint32_t tapped = 0; };
std::map<lv_obj_t*, ShiftState> s_shift;
ShiftState& shift_of(lv_obj_t* kb)
{
    auto it = s_shift.find(kb);
    if(it == s_shift.end()) {
        it = s_shift.emplace(kb, ShiftState{}).first;
        lv_obj_add_event_cb(kb, [](lv_event_t* e) { s_shift.erase(lv_event_get_target_obj(e)); }, LV_EVENT_DELETE, nullptr);
    }
    return it->second;
}
Shift shift_mode(lv_obj_t* kb)
{
    auto it = s_shift.find(kb);
    return it == s_shift.end() ? Shift::Off : it->second.mode;
}
// The layout the state asks for: the same kind (letters / accents), small or capital.
void shift_apply(lv_obj_t* kb, Shift s)
{
    shift_of(kb).mode = s;
    const lv_keyboard_mode_t m = lv_keyboard_get_mode(kb);
    const bool up = s != Shift::Off;
    lv_keyboard_mode_t want = m;
    if(m == LV_KEYBOARD_MODE_TEXT_LOWER || m == LV_KEYBOARD_MODE_TEXT_UPPER) want = up ? LV_KEYBOARD_MODE_TEXT_UPPER : LV_KEYBOARD_MODE_TEXT_LOWER;
    else if(m == LV_KEYBOARD_MODE_USER_1 || m == LV_KEYBOARD_MODE_USER_2) want = up ? LV_KEYBOARD_MODE_USER_2 : LV_KEYBOARD_MODE_USER_1;
    if(want != m) lv_keyboard_set_mode(kb, want);
    else lv_obj_invalidate(kb);                             // (Once to Lock: the same layout, the key looks different)
}
void shift_tap(lv_obj_t* kb)
{
    ShiftState& st = shift_of(kb);
    const uint32_t now = lv_tick_get();
    Shift next = Shift::Off;
    if(st.mode == Shift::Off) next = Shift::Once;
    else if(st.mode == Shift::Once && lv_tick_diff(now, st.tapped) <= kShiftDoubleTapMs) next = Shift::Lock;
    st.tapped = now;
    shift_apply(kb, next);
}

// The shift key of a layout: its own look (the state is seen at once) - an arrow outlined (small letters), filled on a white
// key (one capital), the same with a bar under it (locked). The glyph of its text is not drawn: not every font has it.
void draw_shift(lv_draw_task_t* task, lv_draw_dsc_base_t* base, lv_obj_t* kb, bool held)
{
    if(lv_draw_label_dsc_t* l = lv_draw_task_get_label_dsc(task)) { l->opa = LV_OPA_TRANSP; return; }
    lv_draw_fill_dsc_t* f = lv_draw_task_get_fill_dsc(task);
    if(!f) return;
    const Shift st = shift_mode(kb);
    const bool on = st != Shift::Off;
    lv_color_t c = on ? lv_color_hex(s_kb_light ? 0x16202b : 0xffffff) : lv_color_hex(s_kb_light ? 0xc3ccd6 : 0x5f6d7d);
    if(held) c = lv_color_mix(s_kb_light ? lv_color_black() : lv_color_white(), c, static_cast<uint8_t>(s_kb_light ? LV_OPA_20 : LV_OPA_30));
    f->color = c;
    f->opa = LV_OPA_COVER;
    const lv_color_t ink = lv_color_hex(on ? (s_kb_light ? 0xf4f6f8 : 0x16202b) : (s_kb_light ? 0x16202b : 0xf4f6f8));
    const int32_t w = lv_area_get_width(&task->area), h = lv_area_get_height(&task->area);
    const int32_t s = std::max<int32_t>(std::min(w, h) / 2, 8);                        // the height of the arrow
    const int32_t cx = task->area.x1 + w / 2, top = task->area.y1 + (h - s) / 2 - (st == Shift::Lock ? 2 : 0);
    const int32_t hw = s / 2, sw = std::max<int32_t>(s / 6, 1), mid = top + s * 11 / 20, bot = top + s;
    auto pt = [](int32_t x, int32_t y) { return lv_point_precise_t{ static_cast<lv_value_precise_t>(x), static_cast<lv_value_precise_t>(y) }; };
    if(on) {
        lv_draw_triangle_dsc_t tri;
        lv_draw_triangle_dsc_init(&tri);
        tri.p[0] = pt(cx, top);
        tri.p[1] = pt(cx + hw, mid);
        tri.p[2] = pt(cx - hw, mid);
        tri.color = ink;
        tri.opa = LV_OPA_COVER;
        lv_draw_triangle(base->layer, &tri);
        lv_draw_rect_dsc_t rect;
        lv_draw_rect_dsc_init(&rect);
        rect.bg_color = ink;
        rect.bg_opa = LV_OPA_COVER;
        const lv_area_t stem{ cx - sw, mid, cx + sw, bot };
        lv_draw_rect(base->layer, &rect, &stem);
        if(st == Shift::Lock) {
            const lv_area_t bar{ cx - hw, bot + 3, cx + hw, bot + 5 };                 // (3 px)
            lv_draw_rect(base->layer, &rect, &bar);
        }
        return;
    }
    const lv_point_precise_t outline[] = { pt(cx, top), pt(cx + hw, mid), pt(cx + sw, mid), pt(cx + sw, bot), pt(cx - sw, bot), pt(cx - sw, mid), pt(cx - hw, mid) };
    for(size_t i = 0; i < 7; i++) {
        lv_draw_line_dsc_t line;
        lv_draw_line_dsc_init(&line);
        line.p1 = outline[i];
        line.p2 = outline[(i + 1) % 7];
        line.color = ink;
        line.width = 2;
        line.opa = LV_OPA_COVER;
        line.round_start = line.round_end = 1;
        lv_draw_line(base->layer, &line);
    }
}

} // namespace

bool has_mark(lv_obj_t* obj, uintptr_t m) { return (reinterpret_cast<uintptr_t>(lv_obj_get_user_data(obj)) & m) != 0; }
void set_mark(lv_obj_t* obj, uintptr_t m, bool on)
{
    uintptr_t v = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(obj));
    lv_obj_set_user_data(obj, reinterpret_cast<void*>(on ? (v | m) : (v & ~m)));
}

void end_edit_session(lv_obj_t* ta)
{
    clear_selection(ta);
    set_mark(ta, MARK_TAP_PENDING | MARK_EDITING | MARK_REPLACE | MARK_TYPED, false);
}

void track_press(lv_event_t* e)   // PRESSED / PRESSING on input fields
{
    lv_indev_t* indev = lv_indev_active();
    if(!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_obj_t* obj = lv_event_get_target_obj(e);
    if(lv_event_get_code(e) == LV_EVENT_PRESSED || g_press.obj != obj) { g_press = { obj, p, 0 }; return; }
    int32_t d = std::max(std::abs(p.x - g_press.start.x), std::abs(p.y - g_press.start.y));
    g_press.moved = std::max(g_press.moved, d);
}

// Show text in a textarea bypassing the operator-input filters (accepted_chars / max_length),
// which lv_textarea_set_text would otherwise apply to the displayed value too ("42.3 rpm").
static int s_ta_showing = 0;
bool ta_showing() { return s_ta_showing > 0; }

void ta_show(lv_obj_t* ta, const std::string& text)
{
    // LVGL says "the value changed" for the text set here as for a typed one. It is the tag that is shown, nobody
    // typed: the binding must not take it for an entry (ta_showing) - it wrote the shown, rounded text back to the
    // PLC, and where a write is refused and the tag shown again, it did so without end (review 5, FR1 and A1).
    struct Showing { Showing() { s_ta_showing++; } ~Showing() { s_ta_showing--; } } showing;
    // a copy: LVGL (9.6) owns its list and frees it when another one is set
    const char* list = lv_textarea_get_accepted_chars(ta);
    const bool filtered = list != nullptr;
    const std::string accepted = filtered ? list : "";
    uint32_t max_len = lv_textarea_get_max_length(ta);
    lv_textarea_set_accepted_chars(ta, nullptr);
    lv_textarea_set_max_length(ta, 0);
    lv_textarea_set_text(ta, text.c_str());
    if(filtered) lv_textarea_set_accepted_chars(ta, accepted.c_str());
    lv_textarea_set_max_length(ta, max_len);
}

// A short note next to a field, on the top layer (what may be typed; a value that was not written). One at a time.
lv_obj_t* s_note = nullptr;
static std::map<lv_obj_t*, std::string> s_field_units;   // a number field -> its "unit" (beside the box of the band)
void set_field_unit(lv_obj_t* ta, const std::string& unit)
{
    if(unit.empty()) return;
    if(s_field_units.emplace(ta, unit).second)
        lv_obj_add_event_cb(ta, [](lv_event_t* e) { s_field_units.erase(lv_event_get_target_obj(e)); }, LV_EVENT_DELETE, nullptr);
    else s_field_units[ta] = unit;
}
std::map<lv_obj_t*, Binding*> s_number_fields;   // a number field -> its binding (its range in the band of the keyboard)
bool s_note_is_error() { return s_note_error; }
void hide_note()
{
    if(s_note_timer) { lv_timer_delete(s_note_timer); s_note_timer = nullptr; }
    if(s_note) { lv_obj_delete(s_note); s_note = nullptr; }
}
static lv_obj_t* s_note_near = nullptr;           // the field the note is about
// Above the field when there is room, else below it - and clear of what is in avoid (the open keyboard and its band):
// where both places touch it, above or below all of it. Where nothing is clear the note goes (avoid given), else it
// stays below the field.
static void place_note(const std::vector<lv_obj_t*>& avoid)
{
    if(!s_note || !s_note_near || !lv_obj_is_valid(s_note_near)) return;
    lv_obj_update_layout(s_note);
    std::vector<lv_area_t> keep;
    for(lv_obj_t* o : avoid)
        if(o && lv_obj_is_valid(o) && !lv_obj_is_hidden(o)) {
            lv_obj_update_layout(o);
            lv_area_t k;
            lv_obj_get_coords(o, &k);
            keep.push_back(k);
        }
    lv_area_t a;
    lv_obj_get_coords(s_note_near, &a);
    const int32_t w = lv_obj_get_width(s_note), h = lv_obj_get_height(s_note);
    const int32_t sh = lv_obj_get_height(lv_layer_top());
    std::vector<int32_t> ys{ a.y1 - h - 2, a.y2 + 3 };
    if(!keep.empty()) {
        int32_t top = keep[0].y1, bottom = keep[0].y2;
        for(const lv_area_t& k : keep) top = std::min(top, k.y1), bottom = std::max(bottom, k.y2);
        ys.push_back(top - h - 2);
        ys.push_back(bottom + 3);
    }
    for(const int32_t y : ys) {
        if(y < 0 || y + h > sh) continue;
        const lv_area_t n{ a.x1, y, a.x1 + w - 1, y + h - 1 };
        bool clear = true;
        for(const lv_area_t& k : keep) clear = clear && !(n.x1 <= k.x2 && k.x1 <= n.x2 && n.y1 <= k.y2 && k.y1 <= n.y2);
        if(!clear) continue;
        lv_obj_set_pos(s_note, n.x1, n.y1);
        return;
    }
    if(!keep.empty()) { hide_note(); return; }                  // (nothing covers the keyboard and its band)
    lv_obj_set_pos(s_note, a.x1, a.y2 + 3);
}
void show_note(lv_obj_t* near, const std::string& text, bool error, uint32_t ms, const std::vector<lv_obj_t*>& avoid)
{
    hide_note();
    if(!near || text.empty()) return;
    s_note_error = error;
    s_note_near = near;
    s_note = lv_label_create(lv_layer_top());
    lv_label_set_text(s_note, text.c_str());
    lv_obj_set_clickable(s_note, false);
    lv_obj_set_style_bg_opa(s_note, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_note, error ? lv_color_hex(0xC62828) : lv_color_hex(0x37474F), LV_PART_MAIN);
    lv_obj_set_style_text_color(s_note, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(s_note, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(s_note, 4, LV_PART_MAIN);
    lv_obj_set_style_radius(s_note, 4, LV_PART_MAIN);
    place_note(avoid);
    if(s_note && ms) s_note_timer = lv_timer_create([](lv_timer_t*) { s_note_timer = nullptr; if(s_note) { lv_obj_delete(s_note); s_note = nullptr; } }, ms, nullptr),
           lv_timer_set_repeat_count(s_note_timer, 1);
}
void note_keep_clear(const std::vector<lv_obj_t*>& avoid) { place_note(avoid); }

// The OK of a screen keyboard being handled (kb_value_changed): its screen, the field, and whether the field refused it.
static Screen* s_ok_screen = nullptr;
static lv_obj_t* s_ok_field = nullptr;
static bool s_ok_refused = false;
static lv_obj_t* s_refused_selection = nullptr;     // the field whose text was selected by a refusal (backspace and the arrows edit it, a letter replaces it)
bool ok_in_progress(lv_obj_t* ta) { return ta && ta == s_ok_field; }

bool ok_refused(lv_obj_t* ta) { return ok_in_progress(ta) && s_ok_refused; }

bool note_refusal(lv_obj_t* field, const std::string& text)
{
    if(ok_in_progress(field) && s_ok_screen && s_ok_screen->kb_band) {
        s_ok_refused = true;
        // (the edit session ended with the OK - write_from_widget: what is in the field is still typed, the next OK writes it)
        set_mark(field, MARK_TYPED, true);
        s_refused_selection = field;
        select_all(field);                                      // (as on open: the next key replaces it, backspace and the arrows still edit)
        if(s_note && s_note_is_error()) hide_note();            // (an older refusal: the band says the one that counts)
        s_ok_screen->kb_band->error = text;                     // (shown in red once the OK key is done: Impl::on_keyboard_key)
        return true;
    }
    // A plain textarea writes at every key, so its refusal comes while its keyboard is open: the note keeps clear of
    // the keys and the band (the keyboard no longer moves away from the field).
    const std::vector<lv_obj_t*> avoid = keyboard_avoid(field);
    show_note(field, text, true, 4000, avoid);
    return false;
}

bool s_kb_light = false;            // the theme of the project is light: the keyboard is too

void tap_only(lv_event_t* e)
{
    lv_indev_t* in = lv_indev_active();
    if(!in || lv_indev_get_type(in) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t p;
    lv_indev_get_point(in, &p);
    if(lv_event_get_code(e) == LV_EVENT_PRESSED) { s_tap_from = p; return; }
    if(std::abs(p.x - s_tap_from.x) > kTapSlip || std::abs(p.y - s_tap_from.y) > kTapSlip) {
        // (the press is taken away - LV_EVENT_PRESS_LOST, no RELEASED, which is what turns a
        // switch - and nothing new is pressed until the finger is up)
        lv_indev_reset(in, lv_event_get_target_obj(e));
        lv_indev_wait_release(in);
    }
}

// The keys by their kind: letters on one grey, the keys that do something else a step lighter,
// "OK" alone in the colour of the project - the eye finds where typing ends. A key that is
// held is lighter still. (Nothing red: red is for what cannot be undone.)
void kb_draw(lv_event_t* e)
{
    lv_draw_task_t* task = lv_event_get_draw_task(e);
    auto* base = static_cast<lv_draw_dsc_base_t*>(lv_draw_task_get_draw_dsc(task));
    if(!base || base->part != LV_PART_ITEMS) return;
    lv_obj_t* kb = lv_event_get_target_obj(e);
    const KbKey kind = kb_key(lv_buttonmatrix_get_button_text(kb, base->id1));
    // The number pad has "OK" in its two bottom rows: one key two rows high. Each cell draws the
    // whole key (both cells, the gap between them) and its label in the middle: the display draws in
    // bands of a few lines and a band may hold only one of the two cells. (Where both are in a band
    // the lower one draws over the upper one, the same pixels.)
    bool merged_top = false, merged_bottom = false;
    uint32_t other = base->id1;
    if(kind == KbKey::Done && lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER) {
        uint32_t first = LV_BUTTONMATRIX_BUTTON_NONE, second = LV_BUTTONMATRIX_BUTTON_NONE;
        for(uint32_t i = 0; i < 64; i++) {
            const char* t = lv_buttonmatrix_get_button_text(kb, i);
            if(!t) break;
            if(kb_key(t) != KbKey::Done) continue;
            if(first == LV_BUTTONMATRIX_BUTTON_NONE) first = i; else second = i;
        }
        merged_top = base->id1 == first && second != LV_BUTTONMATRIX_BUTTON_NONE;
        merged_bottom = base->id1 == second;
        other = merged_top ? second : first;
    }
    const uint32_t sel = lv_buttonmatrix_get_selected_button(kb);
    const bool held = lv_obj_has_state(kb, LV_STATE_PRESSED) && (sel == base->id1 || ((merged_top || merged_bottom) && sel == other));
    if(const char* t = lv_buttonmatrix_get_button_text(kb, base->id1); t && !std::strcmp(t, HML_KB_SHIFT)) { draw_shift(task, base, kb, held); return; }
    if(merged_top || merged_bottom) {
        const lv_area_t* cells = reinterpret_cast<lv_buttonmatrix_t*>(kb)->button_areas;
        const int32_t step = cells[merged_top ? other : base->id1].y1 - cells[merged_top ? base->id1 : other].y1;     // one row down
        // (the label is centred between the two rows: half a row down from the upper cell, the rest up from the lower one)
        const int32_t move = merged_top ? step / 2 : -(step - step / 2);
        if(lv_draw_task_get_label_dsc(task)) {
            task->area.y1 += move; task->area.y2 += move;
            task->_real_area.y1 += move; task->_real_area.y2 += move;
        }
        else if(merged_top) { task->area.y2 += step; task->_real_area.y2 += step; }
        else { task->area.y1 -= step; task->_real_area.y1 -= step; }
    }
    // (dark: light text on greys; light: dark text on white and a light grey. "OK" has white text on the colour of the project in both)
    if(lv_draw_fill_dsc_t* f = lv_draw_task_get_fill_dsc(task)) {
        lv_color_t c = kind == KbKey::Done ? lv_theme_get_color_primary(kb)
                     : kind == KbKey::Letter ? lv_color_hex(s_kb_light ? 0xffffff : 0x414c59) : lv_color_hex(s_kb_light ? 0xc3ccd6 : 0x5f6d7d);
        if(held) c = lv_color_mix(s_kb_light ? lv_color_black() : lv_color_white(), c, static_cast<uint8_t>(s_kb_light ? LV_OPA_20 : LV_OPA_30));
        f->color = c;
        f->opa = LV_OPA_COVER;
    }
    if(lv_draw_label_dsc_t* l = lv_draw_task_get_label_dsc(task)) l->color = lv_color_hex(s_kb_light && kind != KbKey::Done ? 0x16202b : 0xf4f6f8);
}

// A key was pressed: ours for the word, LVGL's for everything else.
void kb_value_changed(lv_event_t* e)
{
    lv_obj_t* kb = lv_event_get_target_obj(e);
    const uint32_t id = lv_buttonmatrix_get_selected_button(kb);
    KbKey kind = id == LV_BUTTONMATRIX_BUTTON_NONE ? KbKey::Letter : kb_key(lv_buttonmatrix_get_button_text(kb, id));
    lv_obj_t* ta = lv_keyboard_get_textarea(kb);
    // the new-line key of a one-line field ends typing as OK does (LVGL sends READY to the field alone: a refusal closed
    // the keyboard and put the note beside the field; issue #646)
    if(kind == KbKey::Control && ta && lv_textarea_get_one_line(ta) && !std::strcmp(lv_buttonmatrix_get_button_text(kb, id), LV_SYMBOL_NEW_LINE))
        kind = KbKey::Done;
    Screen* scr = static_cast<Screen*>(lv_event_get_user_data(e));
    // a key after a refused OK: the band's red goes - the range again (Impl::on_keyboard_key, after this, shows the band)
    if(kind != KbKey::Done && scr && scr->kb_band) scr->kb_band->error.clear();
    if(kind == KbKey::Control && ta && ta == s_refused_selection && id != LV_BUTTONMATRIX_BUTTON_NONE &&
       static_cast<unsigned char>(lv_buttonmatrix_get_button_text(kb, id)[0]) == 0xEF) {
        clear_selection(ta);                                   // (backspace / arrows after a refusal edit what was typed, not replace it)
        set_mark(ta, MARK_REPLACE, false);
    }
    if(id != LV_BUTTONMATRIX_BUTTON_NONE) {
        // the key that leads to the letters with accents (small / capital): another layout, nothing typed
        const char* txt = lv_buttonmatrix_get_button_text(kb, id);
        if(txt && !std::strcmp(txt, HML_KB_ACCENTS)) { lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_USER_1); return; }
        if(txt && !std::strcmp(txt, HML_KB_ACCENTS_UP)) { lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_USER_2); return; }
        if(txt && !std::strcmp(txt, HML_KB_SHIFT)) { shift_tap(kb); return; }
    }
    // (nothing is written yet: the band's close button still leaves the value as it was. Typed all the same: a number
    // field - accepted characters - sends no VALUE_CHANGED for "", so OK took it as untouched and closed; issue #651)
    if(kind == KbKey::Clear) { if(ta) { lv_textarea_set_text(ta, ""); set_mark(ta, MARK_TYPED, true); } return; }
    if(kind != KbKey::Done) {
        const lv_keyboard_mode_t before = lv_keyboard_get_mode(kb);
        lv_keyboard_def_event_cb(e);
        if(!lv_obj_is_valid(kb) || shift_mode(kb) == Shift::Off) return;
        if(lv_keyboard_get_mode(kb) != before) shift_of(kb).mode = Shift::Off;       // ("abc", "1#": another layout, small letters)
        else if(kind == KbKey::Letter && shift_mode(kb) == Shift::Once) shift_apply(kb, Shift::Off);   // one capital typed
        return;
    }
    const lv_event_code_t code = LV_EVENT_READY;
    if(!ta || !lv_obj_is_valid(ta)) { lv_obj_send_event(kb, code, nullptr); return; }
    // The field first: its binding checks the value. Refused (out of range, not a number, a fraction - note_refusal),
    // the keyboard stays open with what was typed and the band says why; else the keyboard closes (its READY).
    s_ok_screen = scr;
    s_ok_field = ta;
    s_ok_refused = false;
    const lv_result_t res = lv_obj_send_event(ta, code, nullptr);
    const bool refused = s_ok_refused;
    s_ok_screen = nullptr;
    s_ok_field = nullptr;
    s_ok_refused = false;
    if(res != LV_RESULT_OK || refused || !lv_obj_is_valid(kb)) return;
    lv_obj_send_event(kb, code, nullptr);
}

// The letter layouts in the order of the keyboards the people of a language know (#191): German QWERTZ (y and z change
// places), French AZERTY (a and q, z and w; the m stays in the third row - a row keeps its number of keys, and with it
// the widths of kKbCtrl*; for when the system screens have French: not yet). Other languages: QWERTY. The layout follows
// the language of the system screens.
// (copies of the maps with the same strings in other places: LVGL keeps the pointer - one copy per map, kept)
static const char* const* layout_for(const char* const* map, size_t n, const std::string& lang)
{
    static std::map<std::pair<const char* const*, std::string>, std::vector<const char*>> copies;
    std::vector<std::pair<char, char>> swaps;
    if(lang == "de") swaps = { { 'y', 'z' } };
    else if(lang == "fr") swaps = { { 'a', 'q' }, { 'z', 'w' } };
    if(swaps.empty()) return map;
    std::vector<const char*>& v = copies[{ map, lang }];
    if(v.empty()) {
        v.assign(map, map + n);
        auto at = [&](char c) -> int {
            for(size_t i = 0; i < v.size(); i++)
                if(v[i] && v[i][0] && !v[i][1] && std::tolower(static_cast<unsigned char>(v[i][0])) == c) return static_cast<int>(i);
            return -1;
        };
        for(auto [a, b] : swaps) {
            const int i = at(a), j = at(b);
            if(i >= 0 && j >= 0) std::swap(v[static_cast<size_t>(i)], v[static_cast<size_t>(j)]);
        }
    }
    return v.data();
}
#define HML_KB_LAYOUT(m) layout_for(m, sizeof(m) / sizeof((m)[0]), lang)

void install_keyboard_maps(lv_obj_t* kb)
{
    const std::string lang = system_language();
    // the words of the keys that end typing, in the language of the system screens - when the
    // font of the project has their letters (else English, which every font has)
    auto word = [](const char* english, char* out, size_t size) {
        std::string t = sys_text(std::string("key:") + english);
        if(t.rfind("key:", 0) == 0 || !font_file_has(t)) t = english;       // (no entry, or letters that are missing)
        lv_snprintf(out, static_cast<uint32_t>(size), "%s", t.c_str());
    };
    s_kb_decimal[0] = display_locale().decimal;
    word("Clear", s_kb_clear, sizeof s_kb_clear);
    word("OK", s_kb_done, sizeof s_kb_done);
    // (lv_keyboard_set_map() changes the layouts for every keyboard: set again, the words may have changed)
    // the letters with accents: only with a font that has them
    s_kb_accents = font_file_has("äöüßàáâãåæçèéêëìíîïñòóôõøœùúûýÄÖÜÀÁÂÃÅÆÇÈÉÊËÌÍÎÏÑÒÓÔÕØŒÙÚÛÝ€¿");
    if(s_kb_accents) {
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_UPPER, HML_KB_LAYOUT(kKbMapUpperAcc), ctrl_table(kKbCtrlLowerAcc));
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_LOWER, HML_KB_LAYOUT(kKbMapLowerAcc), ctrl_table(kKbCtrlLowerAcc));
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_USER_1, kKbMapAccLower, ctrl_table(kKbCtrlAcc));
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_USER_2, kKbMapAccUpper, ctrl_table(kKbCtrlAcc));
    }
    else {
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_UPPER, HML_KB_LAYOUT(kKbMapUpper), ctrl_table(kKbCtrlLower));
        lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_LOWER, HML_KB_LAYOUT(kKbMapLower), ctrl_table(kKbCtrlLower));
    }
    lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_SPECIAL, kKbMapSpecial, ctrl_table(kKbCtrlSpecial));
    lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_NUMBER, kKbMapNumber, ctrl_table(kKbCtrlNumber));
}

} // namespace ui_detail

void set_keyboard_light(bool light) { s_kb_light = light; ui().set_light_theme(light); }
const char* keyboard_accents_text() { return s_kb_accents ? HML_KB_ACCENTS : ""; }
const char* keyboard_done_text() { return s_kb_done; }
void keyboard_attach(lv_obj_t* kb)
{
    install_keyboard_maps(kb);
    lv_obj_remove_event_cb(kb, lv_keyboard_def_event_cb);
    lv_obj_add_event_cb(kb, kb_value_changed, LV_EVENT_VALUE_CHANGED, nullptr);        // (no screen, no band: only the keys)
    lv_obj_set_send_draw_task_events(kb, true);
    lv_obj_add_event_cb(kb, kb_draw, LV_EVENT_DRAW_TASK_ADDED, nullptr);
}

bool ui_number_pad(lv_obj_t* textarea) { return has_mark(textarea, MARK_NUMBER_PAD); }

// ---------------------------------------------------------------- the edit session of a data display

void Ui::Impl::on_widget_cancel(lv_event_t* e)   // data display: discard the edit, show the tag again
{
    Binding* b = static_cast<Binding*>(lv_event_get_user_data(e));
    end_edit_session(lv_event_get_target_obj(e));
    b->on_tag_changed(b->tag->get(), nullptr);
}
// Data display edit session, tracked with marks on the textarea (has_mark / set_mark):
//   MARK_TAP_PENDING = "tap pending": pressed (or focused) by a pointer, waiting for the CLICKED that is not a scroll
//   MARK_EDITING = "editing": the session started (the text was selected once); later taps only move the cursor
//   MARK_REPLACE = "replace pending": the whole text is selected, the next insert replaces it
// READY / CANCEL / DEFOCUSED end the session; only READY writes.
void Ui::Impl::on_widget_focus(lv_event_t* e)
{
    lv_obj_t* ta = lv_event_get_target_obj(e);
    if(has_mark(ta, MARK_EDITING)) return;
    if(focus_comes_from_pointer()) { set_mark(ta, MARK_TAP_PENDING, true); return; }
    select_all(ta);                                           // keypad / encoder: start editing right away
}
// LVGL 9.6 sends FOCUSED only when the focus moves: a press on the field that already has the
// focus (the usual case after an edit was confirmed) must start the wait for the tap too.
void Ui::Impl::on_widget_press(lv_event_t* e)
{
    lv_obj_t* ta = lv_event_get_target_obj(e);
    if(has_mark(ta, MARK_EDITING)) return;
    if(focus_comes_from_pointer()) set_mark(ta, MARK_TAP_PENDING, true);
}
void Ui::Impl::on_widget_click(lv_event_t* e)
{
    lv_obj_t* ta = lv_event_get_target_obj(e);
    if(!has_mark(ta, MARK_TAP_PENDING)) return;
    if(!is_tap(ta)) return;                                   // slid or dragged off: keep waiting for a real tap
    set_mark(ta, MARK_TAP_PENDING, false);
    select_all(ta);
}
void Ui::Impl::on_widget_insert(lv_event_t* e)   // first key after select-all replaces the old text
{
    lv_obj_t* ta = lv_event_get_target_obj(e);
    set_mark(ta, MARK_TYPED, true);                           // (a key: OK writes now - Binding::on_widget_changed)
    if(!has_mark(ta, MARK_REPLACE)) return;
    const char* txt = static_cast<const char*>(lv_event_get_param(e));
    clear_selection(ta);
    lv_textarea_set_text(ta, "");                             // the pending insert then lands in the empty field
    // backspace / delete on a selection: deleting the selection is all it does
    if(txt && (txt[0] == LV_KEY_DEL || txt[0] == LV_KEY_BACKSPACE) && txt[1] == 0) lv_textarea_set_insert_replace(ta, "");
}
void Ui::Impl::on_widget_edited(lv_event_t* e)   // any other change (e.g. backspace) just drops the selection
{
    lv_obj_t* ta = lv_event_get_target_obj(e);
    if(!ta_showing()) set_mark(ta, MARK_TYPED, true);         // (backspace, "Clear": OK writes now; the tag being shown is not typing)
    if(has_mark(ta, MARK_REPLACE)) clear_selection(ta);
}
void Ui::Impl::on_widget_blur(lv_event_t* e)     // the focus left: what was typed and not confirmed is discarded (said)
{
    lv_obj_t* ta = lv_event_get_target_obj(e);
    Binding* b = static_cast<Binding*>(lv_event_get_user_data(e));
    end_edit_session(ta);
    const std::string typed = lv_textarea_get_text(ta);
    b->on_tag_changed(b->tag->get(), nullptr);
    if(!typed.empty() && typed != lv_textarea_get_text(ta)) show_note(ta, sys_text("Not written: confirm with OK"), true, 4000);
}

// ---------------------------------------------------------------- the keyboard of a screen

// The keyboard closed: the field no longer looks typed into. Its caret (the theme draws it only on a focused field)
// stayed after OK, the band's close or a press beside the keyboard (#652). Only the state goes: a focus group keeps
// the field, and the next tap on it gives the state back (on_textarea_event).
static void drop_caret(lv_obj_t* ta)
{
    if(ta && lv_obj_is_valid(ta)) lv_obj_remove_state(ta, LV_STATE_FOCUSED);
}

void Ui::Impl::on_textarea_event(lv_event_t* e)
{
    lv_obj_t* ta = lv_event_get_target_obj(e);
    Screen* scr = static_cast<Screen*>(lv_event_get_user_data(e));
    if(!scr->keyboard) return;
    lv_event_code_t code = lv_event_get_code(e);
    if(code == LV_EVENT_VALUE_CHANGED) {
        // typed on a hardware keyboard after a refused OK: the field changed, the red is about what it was
        if(scr->kb_band && !ok_in_progress(ta) && keyboard_open(scr) && lv_keyboard_get_textarea(scr->keyboard) == ta)
            scr->kb_band->error.clear();
        update_band(scr, ta);
        return;
    }
    if(code == LV_EVENT_FOCUSED && focus_comes_from_pointer()) return;   // wait for CLICKED: it may be a scroll
    if(code == LV_EVENT_CLICKED && !is_tap(ta)) return;                  // finger slid or left the field: not a tap
    if(code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        lv_keyboard_set_textarea(scr->keyboard, ta);
        lv_obj_add_state(ta, LV_STATE_FOCUSED);                // (its caret: taken away when the keyboard closed, drop_caret)
        // numeric_display marks itself: give it the number pad
        const bool number = has_mark(ta, MARK_NUMBER_PAD);
        lv_keyboard_set_mode(scr->keyboard, number ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
        if(auto it = s_shift.find(scr->keyboard); it != s_shift.end()) it->second.mode = Shift::Off;     // (small letters in every field)
        lv_obj_set_hidden(scr->keyboard, false);
        if(s_note && !s_note_error) hide_note();               // (nothing beside the field covers the band or the keys)
        if(!scr->kb_band) scr->kb_band = make_band(scr);
        scr->kb_band->error.clear();                           // (a refusal was about the field before)
        s_refused_selection = nullptr;
        style_band(scr, ta);                                   // (its height first: the keys make room for it)
        size_keyboard(scr, number);
        place_keyboard(scr, ta);
        show_band(scr, true);
        keyboard_shade(scr, true);                             // (after the keyboard has its place: it may have come to the front)
        update_band(scr, ta);
        // a note that stays (what was typed in the field before was not written, on_widget_blur): clear of the keys and band
        if(s_note) note_keep_clear({ scr->keyboard, scr->kb_band->obj });
        // the handlers of this press that come after this one select the text (on_widget_click): the band looks again
        if(!scr->kb_band->refresh) { scr->kb_band->refresh = true; lv_async_call(&Impl::on_band_refresh, scr); }
    }
    else if(code == LV_EVENT_DEFOCUSED || code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        if(s_note && !s_note_error) hide_note();
        // (the OK key: the value is not checked yet - a refusal keeps the keyboard open; its own READY hides it, kb_value_changed)
        if(code == LV_EVENT_READY && ok_in_progress(ta)) return;
        drop_caret(ta);
        lv_obj_set_hidden(scr->keyboard, true);
        show_band(scr, false);
        keyboard_shade(scr, false);
    }
}
// The keyboard as large as the screen asks for ("100%" wide, "45%" high), but not larger than a finger needs: on a
// 1920x1080 display the number pad was 1920 px wide, four keys of 480 px. The most a key needs (at the dpi of the
// display: larger on a panel of fine pixels) gives the most the keyboard may be; it stays centred where it was aligned.
void Ui::Impl::size_keyboard(Screen* scr, bool number)
{
    lv_obj_t* kb = scr->keyboard;
    if(!scr->kb_req_known) {
        scr->kb_req_w = lv_obj_get_style_width(kb, LV_PART_MAIN);
        scr->kb_req_h = lv_obj_get_style_height(kb, LV_PART_MAIN);
        scr->kb_req_x = lv_obj_get_style_x(kb, LV_PART_MAIN);
        scr->kb_req_y = lv_obj_get_style_y(kb, LV_PART_MAIN);
        scr->kb_req_align = lv_obj_get_style_align(kb, LV_PART_MAIN);
        scr->kb_req_known = true;
    }
    lv_obj_set_align(kb, scr->kb_req_align);
    lv_obj_set_pos(kb, scr->kb_req_x, scr->kb_req_y);
    lv_obj_set_size(kb, scr->kb_req_w, scr->kb_req_h);
    lv_obj_update_layout(scr->obj);
    const int32_t w = lv_obj_get_width(kb), h = lv_obj_get_height(kb);
    lv_display_t* d = lv_obj_get_display(kb);
    const float k = std::max(1.0f, static_cast<float>(d ? lv_display_get_dpi(d) : 130) / 130.0f);
    // number pad: 4 columns (5 units: 96 px each), 4 rows of 80 px; letters: 13 columns of about 77 px, 4 rows of 85 px
    const int32_t max_w = static_cast<int32_t>((number ? 480.0f : 1000.0f) * k), max_h = static_cast<int32_t>((number ? 320.0f : 340.0f) * k);
    if(w > max_w || h > max_h) lv_obj_set_size(kb, std::min(w, max_w), std::min(h, max_h));
    // the band comes on top of the keys (style_band): where both do not fit, the keys give up height, the band never
    if(const int32_t bh = band_height(scr)) {
        lv_obj_update_layout(scr->obj);
        const int32_t room = lv_obj_get_content_height(scr->obj);
        if(lv_obj_get_height(kb) + bh > room) lv_obj_set_height(kb, std::max<int32_t>(room - bh, 0));
    }
}
// The keyboard stays where the screen put it (an edge, as a rule) - also when it hides the field: its band shows the
// field's name and what is typed. One exception, on a large display: see near_field.
void Ui::Impl::place_keyboard(Screen* scr, lv_obj_t* ta)
{
    lv_obj_t* kb = scr->keyboard;
    const lv_align_t align = lv_obj_get_style_align(kb, LV_PART_MAIN);
    const bool edge = align == LV_ALIGN_BOTTOM_MID || align == LV_ALIGN_TOP_MID;
    lv_obj_update_layout(scr->obj);
    // A keyboard at an edge that is narrower than the screen (a large display: size_keyboard() made it smaller) opens next
    // to the field instead - beside it, else below or above it, where it covers no button and no alarm (keep_clear): the
    // eyes and the finger stay where the value is. Where every place covers something it stays where the screen put it.
    if(edge) near_field(scr, ta);
    // ... and never outside the display: a keyboard placed below the end of a long screen (y 600 on a display of 480)
    // scrolled into reach before 0.18.1; floating, it stays put and opened out of reach (#962). It comes in by as much.
    lv_obj_update_layout(scr->obj);
    lv_area_t a;
    lv_obj_get_coords(kb, &a);
    if(lv_display_t* d = lv_obj_get_display(kb)) {
        const int32_t dw = lv_display_get_horizontal_resolution(d), dh = lv_display_get_vertical_resolution(d);
        const int32_t dx = a.x1 < 0 ? -a.x1 : a.x2 >= dw ? std::max<int32_t>(dw - 1 - a.x2, -a.x1) : 0;
        int32_t dy = a.y1 < 0 ? -a.y1 : a.y2 >= dh ? std::max<int32_t>(dh - 1 - a.y2, -a.y1) : 0;
        // The band has room above the keys or below them (put_band); in a low popup with the keyboard a few px from its
        // bottom it had neither, and was cut at the edge: the keys go down by what is missing above them.
        lv_area_t s;
        lv_obj_get_coords(scr->obj, &s);
        const int32_t bh = band_height(scr), above = a.y1 + dy - s.y1, below = std::min(s.y2, dh - 1) - (a.y2 + dy);
        if(above < bh && below < bh && above + below >= bh) dy += bh - above;
        // (x / y may be a percent - "y": "80%": px added to it broke it; the place in px is what moves)
        if(dx || dy) {
            const int32_t sx = lv_obj_get_style_x(kb, LV_PART_MAIN), sy = lv_obj_get_style_y(kb, LV_PART_MAIN);
            lv_obj_t* parent = lv_obj_get_parent(kb);
            const int32_t px = LV_COORD_IS_PCT(sx) ? lv_obj_get_content_width(parent) * LV_COORD_GET_PCT(sx) / 100 : sx;
            const int32_t py = LV_COORD_IS_PCT(sy) ? lv_obj_get_content_height(parent) * LV_COORD_GET_PCT(sy) / 100 : sy;
            lv_obj_set_pos(kb, px + dx, py + dy);
        }
    }
    put_band(scr);
}
// What a keyboard opened next to a field must not cover: what a person presses (buttons, switches, sliders, lists,
// fields, anything with an action - a stop button above all) and the alarms (list, banner). Their areas, on the screen.
void Ui::Impl::keep_clear(lv_obj_t* obj, const Screen* scr, lv_obj_t* ta, std::vector<lv_area_t>& out)
{
    if(obj == scr->keyboard || (scr->kb_band && obj == scr->kb_band->obj) || obj == scr->kb_shade || obj == ta || lv_obj_is_hidden(obj)) return;
    bool pressed = has_mark(obj, MARK_KEEP_CLEAR);
    static const lv_obj_class_t* const kinds[] = { &lv_button_class, &lv_switch_class, &lv_slider_class, &lv_arc_class, &lv_dropdown_class,
                                                   &lv_roller_class, &lv_textarea_class, &lv_checkbox_class, &lv_buttonmatrix_class };
    for(const lv_obj_class_t* k : kinds) pressed = pressed || lv_obj_check_type(obj, k);
    if(!pressed && lv_obj_is_clickable(obj))
        for(uint32_t i = 0; i < lv_obj_get_event_count(obj); i++)
            if(lv_event_dsc_get_cb(lv_obj_get_event_dsc(obj, i)) == &Impl::on_action_event) { pressed = true; break; }
    if(pressed) {
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        out.push_back(a);
        return;                                                  // (what is in it is covered with it)
    }
    for(uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) keep_clear(lv_obj_get_child(obj, static_cast<int32_t>(i)), scr, ta, out);
}
bool Ui::Impl::near_field(Screen* scr, lv_obj_t* ta)
{
    lv_obj_t* kb = scr->keyboard;
    const int32_t sw = lv_obj_get_width(scr->obj), sh = lv_obj_get_height(scr->obj);
    // the keys and their band on top of them: one block (put_band puts the band above the keys there)
    const int32_t bh = band_height(scr);
    const int32_t kw = lv_obj_get_width(kb), kh = lv_obj_get_height(kb) + bh;
    const int32_t gap = 8;
    if(kw + 2 * gap > sw) return false;                          // as wide as the screen: its edge
    lv_area_t a, s;
    lv_obj_get_coords(ta, &a);
    lv_obj_get_coords(scr->obj, &s);
    const int32_t ax1 = a.x1 - s.x1, ax2 = a.x2 + 1 - s.x1, ay1 = a.y1 - s.y1, ay2 = a.y2 + 1 - s.y1;   // (x2 / y2: the last pixel)
    // the places, in this order: beside the field (a form is a column of fields), then below it, then above it
    const int32_t y_side = std::clamp(ay1, gap, std::max(gap, sh - kh - gap));
    const int32_t x_mid = std::clamp((ax1 + ax2) / 2 - kw / 2, gap, std::max(gap, sw - kw - gap));
    std::vector<lv_point_t> places;
    if(ax2 + gap + kw <= sw - gap) places.push_back({ ax2 + gap, y_side });
    if(ax1 - gap - kw >= gap) places.push_back({ ax1 - gap - kw, y_side });
    if(ay2 + gap + kh <= sh) places.push_back({ x_mid, ay2 + gap });
    if(ay1 - gap - kh >= 0) places.push_back({ x_mid, ay1 - gap - kh });
    std::vector<lv_area_t> clear;
    keep_clear(scr->obj, scr, ta, clear);
    for(const lv_point_t& p : places) {
        const lv_area_t k{ s.x1 + p.x, s.y1 + p.y, s.x1 + p.x + kw - 1, s.y1 + p.y + kh - 1 };
        bool covers = false;
        for(const lv_area_t& c : clear) covers = covers || (k.x1 <= c.x2 && c.x1 <= k.x2 && k.y1 <= c.y2 && c.y1 <= k.y2);
        if(covers) continue;
        lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);
        lv_obj_set_pos(kb, p.x, p.y + bh);
        lv_obj_move_foreground(kb);
        return true;
    }
    return false;                                                // every place covers something: where the screen put it
}
// ---- the band of the keyboard: the field's name, a box with what is typed, a close button; the range or an error ----
// The keyboard stays at its edge and may hide the field: the band shows which value is typed and what may be typed.
// The keys still type into the field (its selection, its cursor, its marks): the box mirrors it.
namespace {
std::map<lv_obj_t*, Screen::KbBand*> s_bands;      // a keyboard -> its band (keyboard_band, for the tests)
std::set<Screen*> s_kb_screens;                    // the screens whose keyboard was opened and not closed since (badge_hold_sync)
constexpr int32_t kBandPad = 4, kBandGap = 6, kBandRowGap = 2, kCloseW = 44, kCloseH = 36, kBoxBorder = 2;
constexpr uint32_t kBandRed = 0xC62828;
const lv_font_t* band_font()                        // the name and the line: small (the project's font, 14 px)
{
    static const json size = 14;
    return font_from_json(&size);
}
uint32_t utf8_chars(const std::string& s)
{
    uint32_t n = 0;
    for(unsigned char c : s) n += (c & 0xC0) != 0x80;       // (every byte but those that go on a letter)
    return n;
}
} // namespace

Screen::KbBand* Ui::Impl::make_band(Screen* scr)
{
    auto* b = new Screen::KbBand;
    lv_obj_t* o = lv_obj_create(scr->obj);
    b->obj = o;
    lv_obj_remove_style_all(o);
    lv_group_remove_obj(o);
    lv_obj_set_ignore_layout(o, true);
    lv_obj_set_floating(o, true);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_scroll_chain(o, false);
    lv_obj_set_gesture_bubble(o, false);
    lv_obj_set_clickable(o, true);                           // a press on it is its own, not one beside the keyboard ...
    lv_obj_set_click_focusable(o, false);     // ... and it leaves the focus with the field
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_hidden(o, true);
    auto small_label = [o]() {
        lv_obj_t* l = lv_label_create(o);
        lv_obj_set_style_text_font(l, band_font(), LV_PART_MAIN);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_text(l, "");
        return l;
    };
    b->name = small_label();
    b->box = lv_label_create(o);
    lv_label_set_long_mode(b->box, LV_LABEL_LONG_MODE_CLIP);
    lv_label_set_text(b->box, "");
    lv_obj_set_style_border_width(b->box, kBoxBorder, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b->box, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(b->box, 8, LV_PART_MAIN);
    lv_obj_set_style_radius(b->box, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b->box, lv_color_hex(0x3d6fd6), LV_PART_SELECTED);      // (as a selection in a field)
    lv_obj_set_style_text_color(b->box, lv_color_white(), LV_PART_SELECTED);
    b->cursor = lv_obj_create(b->box);
    lv_obj_remove_style_all(b->cursor);
    lv_obj_set_style_bg_opa(b->cursor, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_width(b->cursor, 2);
    lv_obj_set_clickable(b->cursor, false);
    b->unit = small_label();
    b->close = lv_obj_create(o);
    lv_obj_remove_style_all(b->close);
    lv_group_remove_obj(b->close);
    lv_obj_set_size(b->close, kCloseW, kCloseH);
    lv_obj_set_style_bg_opa(b->close, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b->close, 4, LV_PART_MAIN);
    lv_obj_set_clickable(b->close, true);
    lv_obj_set_click_focusable(b->close, false);
    lv_obj_set_scroll_chain(b->close, false);
    lv_obj_t* x = lv_label_create(b->close);
    lv_label_set_text(x, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_font(x, &lv_font_montserrat_18, LV_PART_MAIN);
    lv_obj_center(x);
    lv_obj_add_event_cb(b->close, &Impl::on_band_close, LV_EVENT_CLICKED, scr);
    b->line = small_label();
    lv_obj_set_style_pad_hor(b->line, 4, LV_PART_MAIN);
    lv_obj_set_style_radius(b->line, 2, LV_PART_MAIN);
    lv_obj_add_event_cb(o, [](lv_event_t* e) {
        Screen* s = static_cast<Screen*>(lv_event_get_user_data(e));
        Screen::KbBand* band = s->kb_band;
        if(!band) return;
        if(band->refresh) lv_async_call_cancel(&Impl::on_band_refresh, s);
        s_kb_screens.erase(s);
        badge_hold_sync();
        for(auto it = s_bands.begin(); it != s_bands.end();) it = it->second == band ? s_bands.erase(it) : std::next(it);
        s->kb_band = nullptr;
        delete band;
    }, LV_EVENT_DELETE, scr);
    s_bands[scr->keyboard] = b;
    return b;
}

// The colours (the keyboard's theme), the box in the font of the field, and from that the height of the band.
void Ui::Impl::style_band(Screen* scr, lv_obj_t* ta)
{
    Screen::KbBand* b = scr->kb_band;
    if(!b) return;
    const bool light = s_kb_light;
    lv_obj_set_style_bg_color(b->obj, lv_color_hex(light ? 0xdde3ea : 0x20262e), LV_PART_MAIN);       // (as the keyboard)
    lv_obj_set_style_text_color(b->name, lv_color_hex(light ? 0x16202b : 0xc9d1da), LV_PART_MAIN);
    lv_obj_set_style_text_color(b->unit, lv_color_hex(light ? 0x16202b : 0xc9d1da), LV_PART_MAIN);
    lv_obj_set_style_bg_color(b->box, lv_color_hex(light ? 0xffffff : 0x0f151d), LV_PART_MAIN);
    lv_obj_set_style_text_color(b->box, lv_color_hex(light ? 0x16202b : 0xffffff), LV_PART_MAIN);
    lv_obj_set_style_bg_color(b->cursor, lv_theme_get_color_primary(scr->keyboard), LV_PART_MAIN);
    lv_obj_set_style_bg_color(b->close, lv_color_hex(light ? 0xc3ccd6 : 0x5f6d7d), LV_PART_MAIN);       // (as the other control keys)
    lv_obj_set_style_text_color(b->close, lv_color_hex(light ? 0x16202b : 0xf4f6f8), LV_PART_MAIN);
    const lv_font_t* font = lv_obj_get_style_text_font(ta, LV_PART_MAIN);
    lv_obj_set_style_text_font(b->box, font, LV_PART_MAIN);
    const int32_t text_h = lv_font_get_line_height(font);
    b->row_h = std::max<int32_t>(kCloseH, text_h + 2 * kBoxBorder + 4);
    b->line_h = lv_font_get_line_height(band_font()) + 2;
    const int32_t room = b->row_h - 2 * kBoxBorder - text_h;   // (the text in the middle of the box)
    lv_obj_set_style_pad_top(b->box, room / 2, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(b->box, room - room / 2, LV_PART_MAIN);
    lv_obj_set_height(b->cursor, text_h);
    lv_obj_set_height(b->obj, band_height(scr));
}
int32_t Ui::Impl::band_height(Screen* scr)
{
    const Screen::KbBand* b = scr ? scr->kb_band : nullptr;
    return b ? kBandPad + b->row_h + kBandRowGap + b->line_h + kBandPad : 0;
}
// Against the keyboard, as wide as it: above it (its inner side at the bottom edge, and next to a field: near_field
// left the room), below it where there is no room above (a keyboard at the top edge).
void Ui::Impl::put_band(Screen* scr)
{
    Screen::KbBand* b = scr->kb_band;
    if(!b) return;
    lv_obj_update_layout(scr->obj);
    lv_area_t k, s, c;
    lv_obj_get_coords(scr->keyboard, &k);
    lv_obj_get_coords(scr->obj, &s);
    const int32_t h = band_height(scr);
    const int32_t y = k.y1 - h >= s.y1 ? k.y1 - h : k.y2 + 1;
    lv_obj_set_size(b->obj, lv_area_get_width(&k), h);
    // (in screen coordinates, whatever the padding of the screen and where it is scrolled to - as the shade)
    lv_obj_set_pos(b->obj, 0, 0);
    lv_obj_update_layout(scr->obj);
    lv_obj_get_coords(b->obj, &c);
    lv_obj_set_pos(b->obj, k.x1 - c.x1, y - c.y1);
}
// The badge steps aside while a screen keyboard is open on what is shown (nothing covers the band). Every way a keyboard
// opens or closes goes through show_band, a screen that is shown calls this too, and a band that is deleted: the hold
// is worked out from what is open now, not counted, so it cannot stay.
namespace ui_detail {
void badge_hold_sync()
{
    bool hold = false;
    for(Screen* s : s_kb_screens)
        hold = hold || (s->keyboard && s->obj && s->shown && lv_obj_is_valid(s->keyboard) && !lv_obj_is_hidden(s->keyboard));
    badge_hold(hold);
}
// The keys and the band of the screen keyboard while it is open for this field (a note about the field keeps clear of them).
std::vector<lv_obj_t*> keyboard_avoid(lv_obj_t* field)
{
    std::vector<lv_obj_t*> avoid;
    for(Screen* s : s_kb_screens)
        if(field && s->keyboard && lv_obj_is_valid(s->keyboard) && !lv_obj_is_hidden(s->keyboard) &&
           lv_keyboard_get_textarea(s->keyboard) == field) {
            avoid.push_back(s->keyboard);
            if(s->kb_band && s->kb_band->obj) avoid.push_back(s->kb_band->obj);
        }
    return avoid;
}
} // namespace ui_detail

void Ui::Impl::show_band(Screen* scr, bool on)
{
    if(!scr || !scr->kb_band) return;
    if(on) s_kb_screens.insert(scr); else s_kb_screens.erase(scr);
    lv_obj_set_hidden(scr->kb_band->obj, !on);
    badge_hold_sync();
    if(on) lv_obj_move_foreground(scr->kb_band->obj);
}
void Ui::Impl::update_band(Screen* scr, lv_obj_t* ta)
{
    Screen::KbBand* b = scr ? scr->kb_band : nullptr;
    if(!b || !ta || !keyboard_open(scr) || lv_keyboard_get_textarea(scr->keyboard) != ta) return;
    // the name: the label beside the field in its row (only in a row of its own - a panel: on the screen itself any
    // label before it would be taken for its name)
    std::string name;
    if(lv_obj_t* row = lv_obj_get_parent(ta); row && row != scr->obj)
        for(uint32_t i = 0; i < lv_obj_get_child_count(row); i++) {
            lv_obj_t* c = lv_obj_get_child(row, static_cast<int32_t>(i));
            if(c == ta) break;
            if(lv_obj_check_type(c, &lv_label_class) && lv_label_get_text(c) && *lv_label_get_text(c)) name = lv_label_get_text(c);
        }
    if(name != lv_label_get_text(b->name)) lv_label_set_text(b->name, name.c_str());
    lv_obj_set_hidden(b->name, name.empty());
    // the box: the field's text ("*" for each letter of a password), its selection, its cursor
    std::string text = lv_textarea_get_text(ta);
    if(lv_textarea_get_password_mode(ta)) text = std::string(utf8_chars(text), '*');
    // a field with a unit shows "80 L/min" until a key replaces it: the box has the number, the unit stands beside the
    // box - only the number is typed (#650). (The field keeps its text; selection and cursor are cut to the box's.)
    std::string unit;
    if(auto u = s_field_units.find(ta); u != s_field_units.end()) {
        unit = u->second;
        if(text.size() >= unit.size() && text.compare(text.size() - unit.size(), unit.size(), unit) == 0) text.resize(text.size() - unit.size());
        while(!text.empty() && text.back() == ' ') text.pop_back();
        while(!unit.empty() && unit.front() == ' ') unit.erase(0, 1);
    }
    if(text != lv_label_get_text(b->box)) lv_label_set_text(b->box, text.c_str());
    if(unit != lv_label_get_text(b->unit)) lv_label_set_text(b->unit, unit.c_str());
    lv_obj_set_hidden(b->unit, unit.empty());
    const uint32_t chars = static_cast<uint32_t>(utf8_chars(text));
    lv_obj_t* field_label = lv_textarea_get_label(ta);
    uint32_t sel_a = lv_label_get_text_selection_start(field_label), sel_b = lv_label_get_text_selection_end(field_label);
    if(sel_a != LV_DRAW_LABEL_NO_TXT_SEL) sel_a = std::min(sel_a, chars);
    if(sel_b != LV_DRAW_LABEL_NO_TXT_SEL) sel_b = std::min(sel_b, chars);
    const bool selection = sel_a != LV_DRAW_LABEL_NO_TXT_SEL && sel_b != LV_DRAW_LABEL_NO_TXT_SEL && sel_a != sel_b;
    lv_label_set_text_selection_start(b->box, selection ? sel_a : LV_DRAW_LABEL_NO_TXT_SEL);
    lv_label_set_text_selection_end(b->box, selection ? sel_b : LV_DRAW_LABEL_NO_TXT_SEL);
    // the line: a refusal in red, else the range of a number field
    const bool error = !b->error.empty();
    std::string line = b->error;
    if(!error) {
        auto f = s_number_fields.find(ta);
        const std::string range = f != s_number_fields.end() ? f->second->range_text() : "";
        if(!range.empty()) line = sys_text("Range") + " " + range;
    }
    if(line != lv_label_get_text(b->line)) lv_label_set_text(b->line, line.c_str());
    lv_obj_set_style_bg_color(b->line, lv_color_hex(kBandRed), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b->line, static_cast<lv_opa_t>(error ? LV_OPA_COVER : LV_OPA_TRANSP), LV_PART_MAIN);
    lv_obj_set_style_text_color(b->line, error ? lv_color_white() : lv_color_hex(s_kb_light ? 0x5f6d7d : 0x9aa5b1), LV_PART_MAIN);
    lv_obj_set_style_border_color(b->box, error ? lv_color_hex(kBandRed) : lv_theme_get_color_primary(scr->keyboard), LV_PART_MAIN);

    // where each part goes: row 1 name, box, close; row 2 the line
    const int32_t w = lv_obj_get_style_width(b->obj, LV_PART_MAIN);
    const int32_t close_x = w - kBandPad - kCloseW;
    lv_obj_set_pos(b->close, close_x, kBandPad + (b->row_h - kCloseH) / 2);
    int32_t x = kBandPad;
    if(!name.empty()) {
        lv_point_t size;
        lv_text_get_size(&size, name.c_str(), band_font(), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        const int32_t nw = std::min<int32_t>(size.x + 1, (w - 2 * kBandPad) * 2 / 5);       // (a long name: dots)
        lv_obj_set_size(b->name, nw, LV_SIZE_CONTENT);
        lv_obj_set_pos(b->name, x, kBandPad + (b->row_h - lv_font_get_line_height(band_font())) / 2);
        x += nw + kBandGap;
    }
    int32_t box_end = close_x - kBandGap;                     // (the unit, if any, between the box and the close button)
    if(!unit.empty()) {
        lv_point_t size;
        lv_text_get_size(&size, unit.c_str(), band_font(), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        const int32_t uw = std::min<int32_t>(size.x + 1, (w - 2 * kBandPad) / 4);          // (a long unit: dots)
        lv_obj_set_size(b->unit, uw, LV_SIZE_CONTENT);
        box_end -= uw + kBandGap;
        lv_obj_set_pos(b->unit, box_end + kBandGap, kBandPad + (b->row_h - lv_font_get_line_height(band_font())) / 2);
    }
    const int32_t box_w = std::max<int32_t>(box_end - x, 24);
    lv_obj_set_pos(b->box, x, kBandPad);
    lv_obj_set_size(b->box, box_w, b->row_h);
    lv_obj_set_pos(b->line, kBandPad, kBandPad + b->row_h + kBandRowGap);
    lv_obj_set_size(b->line, w - 2 * kBandPad, b->line_h);
    // numbers to the right as in their field, text to the left - unless it is longer than the box: its end is typed
    lv_point_t size;
    lv_text_get_size(&size, text.c_str(), lv_obj_get_style_text_font(b->box, LV_PART_MAIN), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const bool right = has_mark(ta, MARK_NUMBER_PAD) || size.x > box_w - 2 * (8 + kBoxBorder);
    lv_obj_set_style_text_align(b->box, right ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    // the cursor where the field has it (not while there is a selection: the next key replaces it)
    lv_obj_set_hidden(b->cursor, selection);
    if(!selection) {
        lv_obj_update_layout(b->obj);
        lv_point_t at{ 0, 0 };
        lv_label_get_letter_pos(b->box, std::min<uint32_t>(lv_textarea_get_cursor_pos(ta), chars), &at);
        lv_obj_set_pos(b->cursor, at.x, at.y);
    }
}
void Ui::Impl::band_error(Screen* scr, const std::string& text)
{
    if(!scr || !scr->kb_band) return;
    scr->kb_band->error = text;
    if(keyboard_open(scr)) update_band(scr, lv_keyboard_get_textarea(scr->keyboard));
}
void Ui::Impl::on_band_close(lv_event_t* e) { keyboard_discard(static_cast<Screen*>(lv_event_get_user_data(e))); }   // as "Close"
void Ui::Impl::on_keyboard_key(lv_event_t* e)
{
    Screen* scr = static_cast<Screen*>(lv_event_get_user_data(e));
    if(keyboard_open(scr)) update_band(scr, lv_keyboard_get_textarea(scr->keyboard));
}
void Ui::Impl::on_band_refresh(void* p)
{
    Screen* scr = static_cast<Screen*>(p);
    if(scr->kb_band) scr->kb_band->refresh = false;
    if(keyboard_open(scr)) update_band(scr, lv_keyboard_get_textarea(scr->keyboard));
}
void Ui::Impl::on_keyboard_done(lv_event_t* e)
{
    // Only hide. Re-focusing the textarea here would send LV_EVENT_FOCUSED and re-open it.
    lv_obj_t* kb = lv_event_get_target_obj(e);
    lv_obj_set_hidden(kb, true);
    drop_caret(lv_keyboard_get_textarea(kb));
    Screen* scr = static_cast<Screen*>(lv_event_get_user_data(e));
    show_band(scr, false);
    keyboard_shade(scr, false);
}

// ---- the shade: what is around the keyboard while it is open (issue #385) ----
// A press beside the keyboard puts it away as its "Close" key does - what was typed is discarded, only "OK" writes -
// and goes no further: the press that closes must never work the "Run" or "Stop" under the finger, and neither may
// its release (the pointer is left alone until the finger is lifted). Another input field is the exception: the press
// goes through to it and the input moves there. The shade is drawn slightly dark - "typing; nothing else can be
// pressed" - except over the field that is typed into. A plain blend of four rectangles: no layer, no opacity style.
constexpr lv_opa_t kShadeOpa = static_cast<lv_opa_t>(LV_OPA_40);
static bool s_shade_probe = false;   // looking for what lies under the shade: the shade itself is not there

bool Ui::Impl::opens_keyboard(lv_obj_t* obj)
{
    if(!obj || !lv_obj_check_type(obj, &lv_textarea_class) || lv_obj_has_state(obj, LV_STATE_DISABLED)) return false;
    for(uint32_t i = 0; i < lv_obj_get_event_count(obj); i++)
        if(lv_event_dsc_get_cb(lv_obj_get_event_dsc(obj, i)) == &Impl::on_textarea_event) return true;
    return false;
}
bool Ui::Impl::keyboard_open(const Screen* scr) { return scr && scr->keyboard && !lv_obj_is_hidden(scr->keyboard); }

void Ui::Impl::on_shade_hit_test(lv_event_t* e)
{
    Screen* scr = static_cast<Screen*>(lv_event_get_user_data(e));
    auto* info = static_cast<lv_hit_test_info_t*>(lv_event_get_param(e));
    if(s_shade_probe || !keyboard_open(scr)) { info->res = false; return; }
    s_shade_probe = true;
    lv_point_t p = *info->point;
    lv_obj_t* below = lv_indev_search_obj(scr->obj, &p);
    s_shade_probe = false;
    // (an input field: the press is its own; so is one on the keyboard itself, where the shade lies over it - a
    // keyboard the screen put inside a panel, keyboard_shade)
    // (and one on the band, which lies over the shade: a keyboard in a panel has its band over the panel)
    bool on_band = false;
    for(lv_obj_t* o = below; o && scr->kb_band && !on_band; o = lv_obj_get_parent(o)) on_band = o == scr->kb_band->obj;
    info->res = !(opens_keyboard(below) || below == scr->keyboard || on_band);
}
void Ui::Impl::on_shade_pressed(lv_event_t* e)
{
    Screen* scr = static_cast<Screen*>(lv_event_get_user_data(e));
    if(lv_event_get_target(e) != lv_event_get_current_target(e)) return;     // (a popup: a press in its box is not one beside it)
    if(!keyboard_open(scr)) return;
    lv_obj_t* ta = lv_keyboard_get_textarea(scr->keyboard);
    const std::string typed = ta && lv_obj_is_valid(ta) ? lv_textarea_get_text(ta) : "";
    keyboard_discard(scr);
    if(lv_indev_t* indev = lv_indev_active()) lv_indev_wait_release(indev);  // nothing more of this press, nor its release
    // (nobody pressed "Close": what was typed went away with a press somewhere else - said, as when the focus leaves the field)
    if(ta && lv_obj_is_valid(ta) && !typed.empty() && typed != lv_textarea_get_text(ta)) show_note(ta, sys_text("Not written: confirm with OK"), true, 4000);
}
void Ui::Impl::on_shade_draw(lv_event_t* e)
{
    Screen* scr = static_cast<Screen*>(lv_event_get_user_data(e));
    if(!keyboard_open(scr)) return;
    lv_obj_t* shade = lv_event_get_target_obj(e);
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t all;
    lv_obj_get_coords(shade, &all);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_black();
    dsc.bg_opa = kShadeOpa;
    auto fill = [&](int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
        if(x2 < x1 || y2 < y1) return;
        const lv_area_t a{ x1, y1, x2, y2 };
        lv_draw_rect(layer, &dsc, &a);
    };
    // What stays light: the field that is typed into, the band of the keyboard, and - where the shade lies over it (a
    // keyboard inside a panel) - the keyboard. The rest of the shade, in rectangles: each hole cuts those it meets into
    // the parts around it.
    std::vector<lv_area_t> dark{ all };
    auto leave = [&](lv_obj_t* obj, int32_t grow) {
        if(!obj || !lv_obj_is_valid(obj) || !lv_obj_is_visible(obj)) return;
        lv_area_t hole;
        lv_obj_get_coords(obj, &hole);
        lv_area_increase(&hole, grow, grow);
        std::vector<lv_area_t> next;
        for(const lv_area_t& r : dark) {
            const lv_area_t h{ std::max(hole.x1, r.x1), std::max(hole.y1, r.y1), std::min(hole.x2, r.x2), std::min(hole.y2, r.y2) };
            if(h.x1 > h.x2 || h.y1 > h.y2) { next.push_back(r); continue; }       // (the hole is not in this part)
            if(r.y1 < h.y1) next.push_back({ r.x1, r.y1, r.x2, h.y1 - 1 });       // above it
            if(h.y2 < r.y2) next.push_back({ r.x1, h.y2 + 1, r.x2, r.y2 });       // below it
            if(r.x1 < h.x1) next.push_back({ r.x1, h.y1, h.x1 - 1, h.y2 });       // left of it
            if(h.x2 < r.x2) next.push_back({ h.x2 + 1, h.y1, r.x2, h.y2 });       // right of it
        }
        dark = std::move(next);
    };
    leave(lv_keyboard_get_textarea(scr->keyboard), 3);
    if(lv_obj_get_parent(scr->keyboard) != scr->obj) leave(scr->keyboard, 0);
    if(scr->kb_band) leave(scr->kb_band->obj, 0);
    for(const lv_area_t& r : dark) fill(r.x1, r.y1, r.x2, r.y2);
}

void Ui::Impl::keyboard_shade(Screen* scr, bool on)
{
    if(!scr || !scr->keyboard) return;
    if(!on) { if(scr->kb_shade) lv_obj_set_hidden(scr->kb_shade, true); return; }
    if(!scr->kb_shade) {
        lv_obj_t* shade = lv_obj_create(scr->obj);
        lv_obj_remove_style_all(shade);
        lv_obj_set_ignore_layout(shade, true);
        lv_obj_set_floating(shade, true);
        lv_obj_set_adv_hittest(shade, true);
        lv_obj_set_scrollable(shade, false);
        lv_obj_set_scroll_chain(shade, false);
        lv_obj_set_gesture_bubble(shade, false);
        lv_obj_set_clickable(shade, true);
        lv_obj_add_event_cb(shade, &Impl::on_shade_hit_test, LV_EVENT_HIT_TEST, scr);
        lv_obj_add_event_cb(shade, &Impl::on_shade_pressed, LV_EVENT_PRESSED, scr);
        lv_obj_add_event_cb(shade, &Impl::on_shade_draw, LV_EVENT_DRAW_MAIN, scr);
        scr->kb_shade = shade;
    }
    lv_obj_t* shade = scr->kb_shade;
    lv_obj_set_hidden(shade, false);
    // Over everything of the screen, and right under the keyboard. A keyboard the screen put inside a panel cannot have
    // the shade under it and over the rest of that panel: the shade went under the whole panel, whose other buttons
    // stayed live - the press that closed the keyboard also worked a "Stop" there (review 5, SAF11). There the shade lies
    // over the panel and the keyboard in it: the keyboard's place is left out of what is drawn dark (on_shade_draw) and a
    // press on it goes through to it (on_shade_hit_test). The rule holds wherever the keyboard is: the press that closes
    // it reaches nothing.
    lv_obj_move_foreground(shade);
    if(lv_obj_get_parent(scr->keyboard) == scr->obj) lv_obj_move_foreground(scr->keyboard);
    if(scr->kb_band && !lv_obj_is_hidden(scr->kb_band->obj)) lv_obj_move_foreground(scr->kb_band->obj);   // (over the shade, wherever the keyboard is)
    // as large as the screen (or the box of a popup), whatever its padding, its layout and where it is scrolled to
    lv_obj_set_pos(shade, 0, 0);
    lv_obj_set_size(shade, lv_obj_get_width(scr->obj), lv_obj_get_height(scr->obj));
    lv_obj_update_layout(scr->obj);
    lv_area_t s, p;
    lv_obj_get_coords(shade, &s);
    lv_obj_get_coords(scr->obj, &p);
    lv_obj_set_pos(shade, p.x1 - s.x1, p.y1 - s.y1);
    lv_obj_invalidate(shade);                                 // (the field that is lit may be another one)
}

// As the "Close" key: the keyboard first, then the field - what was typed is gone, the value is the one before.
void Ui::Impl::keyboard_discard(Screen* scr)
{
    if(!keyboard_open(scr)) return;
    lv_obj_t* kb = scr->keyboard;
    lv_obj_t* ta = lv_keyboard_get_textarea(kb);
    if(lv_obj_send_event(kb, LV_EVENT_CANCEL, nullptr) != LV_RESULT_OK) return;
    if(ta && lv_obj_is_valid(ta)) lv_obj_send_event(ta, LV_EVENT_CANCEL, nullptr);
    lv_obj_set_hidden(kb, true);                              // (no field: nothing hid them)
    show_band(scr, false);
    keyboard_shade(scr, false);
}
// A popup: its box is all the shade covers; what is beside the box is the backdrop, which takes the press the same way.
void Ui::Impl::keyboard_outside_press(lv_obj_t* obj, Screen* scr) { lv_obj_add_event_cb(obj, &Impl::on_shade_pressed, LV_EVENT_PRESSED, scr); }

lv_obj_t* keyboard_band(lv_obj_t* kb)
{
    auto it = s_bands.find(kb);
    return it == s_bands.end() ? nullptr : it->second->obj;
}
std::string keyboard_band_text(lv_obj_t* kb, int part)
{
    auto it = s_bands.find(kb);
    if(it == s_bands.end()) return "";
    lv_obj_t* l = part == 0 ? it->second->name : part == 1 ? it->second->box : part == 2 ? it->second->line : part == 3 ? it->second->unit : nullptr;
    return l && !lv_obj_is_hidden(l) ? lv_label_get_text(l) : "";
}

} // namespace hml
