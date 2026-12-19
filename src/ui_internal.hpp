// What the parts of the UI loader share (ui.cpp and ui_*.cpp). Not for the rest of the runtime: ui.hpp is.
//
//   ui.cpp           the Ui class: screens (registering, building, templates), navigation, popups, history
//   ui_style.cpp     colours, fonts, sizes / alignments, image files, "style" properties
//   ui_binding.cpp   "bind" (tag -> widget and back), conditions, "animate"
//   ui_action.cpp    actions ("on_click" ...), "level" (who may operate a widget)
//   ui_input.cpp     text fields: edit session, taps, the note beside a field, the on-screen keyboard
//   ui_widget.cpp    build_widget(): one branch for each "type", layout, the plain chart
//
// The model (Binding, Action, Screen ...) and Ui::Impl are here; everything is in hml::ui_detail, an inline
// namespace: the names are used as before, and they cannot meet a name of another part of the runtime at link time.
#pragma once
#include "locale_fmt.hpp"
#include "sys_tags.hpp"
#include "ui.hpp"
#include "system_i18n.hpp"
#include "texts.hpp"
#include "operation_log.hpp"
#include "script.hpp"
#include "tag.hpp"
#include "users.hpp"
#include "util.hpp"
#include "value_map.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace hml {
struct WriteInput;                // (write_tag.hpp)
inline namespace ui_detail {

// ================================================================ helpers (ui_style.cpp)

int32_t parse_size(const json* v, int32_t dflt);
// "pivot_x" / "pivot_y" of a widget (px, or "50%"); the centre - lv_pct(50) - when it is not there
int32_t parse_pivot(const json* v, const char* key);
lv_align_t parse_align(const std::string& s);
lv_flex_align_t parse_flex_align(const std::optional<std::string>& s, lv_flex_align_t dflt);
lv_screen_load_anim_t parse_anim(const std::string& s);
// Join a JSON array with '\n' (dropdown / roller options).
std::string join_options(const json* arr);
lv_opa_t pct_to_opa(int32_t pct);

// ---- image files ----
// The folder the screen being built belongs to (image paths in styles are relative to it).
extern std::string s_image_base_dir;
// LVGL keeps the pointer of an image path only: the strings live here (one per file).
const char* keep_path(const std::string& path);
// An image of the project as LVGL wants it ("A:<folder>/<file>"), or "" (and a warning).
std::string image_path(const std::string& base_dir, const std::string& src);
// JPEG and BMP can only be shown in their own size (no fit / zoom / rotation).
bool own_size_only(const std::string& src);
bool is_gif(const std::string& src);

void apply_style(lv_obj_t* obj, const json& st, lv_style_selector_t s);
void apply_styles(lv_obj_t* obj, const json& w);

// ================================================================ text fields (ui_input.cpp)

// ---- marks on a text field ----
// LVGL 9.6 has a setter per object flag and none for the LV_OBJ_FLAG_USER_x ones (the functions
// that take a flag are deprecated), so the runtime keeps its own bits in the user data of the
// text area, which nothing else uses.
enum : uintptr_t {
    MARK_NUMBER_PAD  = 1,   // numeric_display: its keyboard is the number pad
    MARK_TAP_PENDING = 2,   // edit session, see Ui::Impl::on_widget_focus and friends
    MARK_EDITING     = 4,
    MARK_REPLACE     = 8,
    MARK_KEEP_CLEAR  = 16,  // alarm_list / alarm_banner: a keyboard that opens next to a field never covers it
    MARK_TYPED       = 32,  // edit session: something was typed (a key, backspace, "Clear") - only then OK writes
};
bool has_mark(lv_obj_t* obj, uintptr_t m);
void set_mark(lv_obj_t* obj, uintptr_t m, bool on);
void end_edit_session(lv_obj_t* ta);
void track_press(lv_event_t* e);   // PRESSED / PRESSING on input fields
// Show text in a textarea bypassing the operator-input filters (accepted_chars / max_length).
void ta_show(lv_obj_t* ta, const std::string& text);
bool ta_showing();                      // ta_show is setting a text now: the "value changed" LVGL sends is not an entry
// A switch or a checkbox changes on a tap - not when the finger slid over it.
void tap_only(lv_event_t* e);

// The on-screen keyboard: its layouts, the colours of its keys, the two keys that end typing.
extern bool s_kb_light;             // the theme of the project is light: the keyboard is too
void kb_draw(lv_event_t* e);
void kb_value_changed(lv_event_t* e);
void install_keyboard_maps(lv_obj_t* kb);

// ================================================================ model

enum class Widget { Panel, Label, Button, Switch, Checkbox, Slider, Bar, Arc, Led, Dropdown, Roller, Textarea, Image, Chart, Spinner, Keyboard, Line, Meter, DateTime, Shape };
enum class BindKind { Text, Value, Checked, Visible, Enabled, BgColor, TextColor, BorderColor, ImageRecolor, Options, Anim, Fill, Stroke, X, Y, Rotation };
enum class Cmp { None, Eq, Ne, Gt, Lt, Ge, Le };

struct Screen;

// ---- "animate": a property of a widget that moves by itself -------------------------------
// { "prop": "opa", "from": 100, "to": 30, "time": 600, "playback": true, "when": { "tag": "alarm", "eq": 1 } }
// It runs while its screen is shown and its "when" holds (always, without one); when it stops
// the property goes back to what it was (rest).
struct AnimSpec {
    enum class Prop { Opa, X, Y, W, H, Rotation, Zoom, BgColor, TextColor, Frames };
    lv_obj_t*   obj = nullptr;
    Screen*     screen = nullptr;
    bool        image = false;            // an image widget: rotation / zoom are its own (cheaper than a transform)
    Prop        prop = Prop::Opa;
    int32_t     from = 0, to = 0, rest = 0;
    lv_color_t  c_from{}, c_to{}, c_rest{};
    std::vector<std::string> files;       // Frames: the pictures in order ("A:..." paths)
    std::string rest_file;
    uint32_t    time = 1000, delay = 0;
    uint32_t    repeat = 0;               // 0 = for ever
    bool        playback = false;
    lv_anim_path_cb_t path = lv_anim_path_linear;
    bool        cond = true;              // what "when" says now
    bool        running = false;

    void apply(int32_t v) const
    {
        switch(prop) {
            case Prop::Opa: lv_obj_set_style_opa(obj, static_cast<lv_opa_t>(v), LV_PART_MAIN); break;
            case Prop::X: lv_obj_set_x(obj, v); break;
            case Prop::Y: lv_obj_set_y(obj, v); break;
            case Prop::W: lv_obj_set_width(obj, v); break;
            case Prop::H: lv_obj_set_height(obj, v); break;
            case Prop::Rotation:
                if(image) lv_image_set_rotation(obj, v);
                else lv_obj_set_style_transform_rotation(obj, v, LV_PART_MAIN);
                break;
            case Prop::Zoom:
                if(image) lv_image_set_scale(obj, static_cast<uint32_t>(v));
                else { lv_obj_set_style_transform_scale_x(obj, v, LV_PART_MAIN); lv_obj_set_style_transform_scale_y(obj, v, LV_PART_MAIN); }
                break;
            case Prop::BgColor: lv_obj_set_style_bg_color(obj, lv_color_mix(c_to, c_from, static_cast<uint8_t>(v)), LV_PART_MAIN); break;
            case Prop::TextColor: lv_obj_set_style_text_color(obj, lv_color_mix(c_to, c_from, static_cast<uint8_t>(v)), LV_PART_MAIN); break;
            case Prop::Frames: {
                if(files.empty()) break;
                const size_t i = std::min<size_t>(static_cast<size_t>(v < 0 ? 0 : v), files.size() - 1);
                if(lv_image_get_src(obj) != files[i].c_str()) lv_image_set_src(obj, files[i].c_str());
                break;
            }
        }
    }
    void to_rest() const
    {
        switch(prop) {
            case Prop::BgColor: lv_obj_set_style_bg_color(obj, c_rest, LV_PART_MAIN); break;
            case Prop::TextColor: lv_obj_set_style_text_color(obj, c_rest, LV_PART_MAIN); break;
            case Prop::Frames: if(!rest_file.empty()) lv_image_set_src(obj, rest_file.c_str()); break;
            default: apply(rest);
        }
    }
    static void exec(void* var, int32_t v) { static_cast<AnimSpec*>(var)->apply(v); }
    void stop()
    {
        if(!running) return;
        running = false;
        lv_anim_delete(this, &AnimSpec::exec);
        to_rest();
    }
    void start()
    {
        if(running) return;
        running = true;
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, this);
        lv_anim_set_exec_cb(&a, &AnimSpec::exec);
        lv_anim_set_values(&a, from, to);
        lv_anim_set_duration(&a, time);
        lv_anim_set_delay(&a, delay);
        if(playback) lv_anim_set_reverse_duration(&a, time);
        lv_anim_set_repeat_count(&a, repeat ? repeat : LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&a, path);
        lv_anim_start(&a);
    }
    void update();   // start or stop, by "when" and by whether the screen is shown (defined after Screen)
};

struct Binding {
    lv_obj_t*   obj = nullptr;        // the widget (for buttons with text: the inner label for Text)
    Screen*     screen = nullptr;     // the screen the widget is on
    bool        stale = false;        // the tag changed while that screen was not shown
    Widget      wk = Widget::Panel;
    BindKind    kind = BindKind::Text;
    Tag*        tag = nullptr;
    std::string format;
    bool        invert = false;
    Cmp         cmp = Cmp::None;
    double      cmp_num = 0;
    std::string cmp_str;
    bool        cmp_is_str = false;
    Tag*        cmp_tag = nullptr;    // compare against another tag's live value instead of a constant
    double      scale = 1, offset = 0;    // widget = tag * scale + offset (Value)
    // bind.bg_color / text_color / fill / stroke "map": value -> color (fill / stroke: an empty one is "none", no paint)
    ValueMap<std::optional<lv_color_t>> color_map;
    ValueMap<std::string> text_map;      // bind.text "map": value -> text ("@ID" resolved)
    std::vector<std::pair<double, std::string>> src_map;   // bind.src "map": value -> image file
    std::string default_src, base_dir;
    bool        has_src_map = false;
    AnimSpec*   anim = nullptr;       // BindKind::Anim: the animation whose "when" this is
    lv_style_selector_t part = LV_PART_MAIN;
    bool        two_way = false;
    // A two-way widget the person holds (a slider dragged, an arc turned): what the tag says meanwhile is not shown - the
    // values read lag behind the finger (a PLC tag shows what is read: #483). Let go: the read after the last write shows
    // the tag (Tag::show_again), or at once when nothing was written (release()).
    bool        held_back = false;
    void        release();
    // A slider / an arc wrote every value it passed while it was dragged - a tap on an arc wrote 4, 8, 12, 16 (#721):
    // the PLC got values nobody chose. With write_on_release ("write_on": "release", the default) a value moved by the
    // finger waits (pending_write) and the one it is let go at is written, at RELEASED / PRESS_LOST. Keys and an
    // encoder have no release: each step is written. A widget deleted while held (another screen) writes nothing.
    bool        write_on_release = false;
    bool        pending_write = false;
    std::optional<double> vmin, vmax;     // numeric_display "min"/"max": clamp what the operator typed
    bool        commit_on_ready = false;  // data displays: write on READY (OK / Enter) only; CANCEL and DEFOCUSED show the tag again
    // A dropdown / a roller whose tag holds a value that is none of its options: it shows "? (7)", not an option
    // (review 5, SAF9: 7 was shown as the last option, -1 as the first). The roller has that text as one more entry
    // at its end while it lasts; rolling to it writes nothing.
    bool        unknown = false;
    std::string unknown_text;             // (the dropdown keeps the pointer)
    // A colour binding: what the widget had before the binding set anything (its own local style, or none), put back
    // for a value the map does not know and that has no "default" - it kept the colour of the value before.
    struct OwnProp { bool local = false; lv_style_value_t value{}; };
    OwnProp     own_color, own_opa;
    void keep_own(lv_style_prop_t color, lv_style_prop_t opa);
    void put_color(lv_style_prop_t color, lv_style_prop_t opa, const std::optional<lv_color_t>& c);

    bool condition(const Value& v) const;
    std::optional<lv_color_t> map_color(const Value& v) const;
    void apply_value(double n);
    void on_tag_changed(const Value& v, const void* source);
    // A tag notification. Widgets of a screen that is not shown are not touched: with many
    // screens most notifications would go to widgets nobody sees. They are brought up to date
    // when their screen is shown (Impl::refresh_stale).
    void tag_event(const Value& v, const void* source);
    void on_widget_changed(lv_obj_t* target);
    void write_from_widget(lv_obj_t* target);
    // through write_tag; refused: the widget shows the tag again (said). written: the value written (a tag its device
    // reads shows it only after the next read - #483: the widget shows what was written until then)
    bool write(lv_obj_t* target, const WriteInput& in, Value* written = nullptr);
    std::optional<double> typed_number(lv_obj_t* target);     // what a number field holds: the whole text is a number, else nothing (said)
    // What may be typed into a number field: "min"/"max" of the widget and the limits of the tag, in the widget's units
    // ("lo – hi", "≥ lo", "≤ hi"; "" = anything).
    bool range(double& lo, double& hi, bool& has_lo, bool& has_hi) const;
    std::string range_text() const;
};

// A short note next to a field, on the top layer (what may be typed; a value that was not written). One at a time.
extern lv_obj_t* s_note;
void set_field_unit(lv_obj_t* ta, const std::string& unit);   // the "unit" of a number field that is typed into (ui_input.cpp)
extern std::map<lv_obj_t*, Binding*> s_number_fields;   // a number field -> its binding (its range in the band of the keyboard)
void hide_note();
bool s_note_is_error();                 // the note shown is a red one (a value that was not written)
// avoid: what the note must not cover (an open keyboard and its band): above or below the field, else above or below them
void show_note(lv_obj_t* near, const std::string& text, bool error, uint32_t ms, const std::vector<lv_obj_t*>& avoid = {});
void note_keep_clear(const std::vector<lv_obj_t*>& avoid);   // the note shown now: moved clear of these (or gone)
std::vector<lv_obj_t*> keyboard_avoid(lv_obj_t* field);       // the keys and band of the keyboard open for this field
void badge_hold_sync();                                       // the badge steps aside while a keyboard is open on what is shown
// A value that is not written, said: field is the one whose OK of the screen keyboard is being handled - the band says
// it in red, the OK is refused (the keyboard stays open, what was typed stays) and true; else a red note by the field
// and false (the caller shows the tag again, as before).
bool note_refusal(lv_obj_t* field, const std::string& text);
bool ok_in_progress(lv_obj_t* ta);          // the OK of a screen keyboard is being handled for this field
// The OK of the screen keyboard on this field is being handled and the field refused it: its on_ready actions do not run.
bool ok_refused(lv_obj_t* ta);
// The binding shows what a device tag says: it is greyed while that tag is stale (Ui::show_stale). Every kind is, for
// a tag a driver reads - or a condition that compares with such a tag.
bool binding_shows_stale(const Binding& b);
// How a stale widget looks (state LV_STATE_USER_4): its colours go some of the way towards grey. One that fills a
// place - a background, a picture, in it or in one of its children - stays as solid as it was: what it covers must not
// show through (a "HIGH" lamp over the "NORMAL" one). One that is a text or lines only is drawn a little faint as well
// (LV_STATE_USER_3): there is nothing a colour could go grey on. Its texts stay readable (stale_readable).
lv_style_t* stale_style();
void add_stale_styles(lv_obj_t* obj);   // once per widget, when it is made
bool set_stale(lv_obj_t* obj, bool stale);   // true: it changed
// The widget a binding of obj greys: obj, or the button whose text obj is (its fill is greyed too - review 5, Z3).
lv_obj_t* stale_widget(lv_obj_t* obj);
// The widgets built with a "name" (ui_widget.cpp; Ui::named_widgets): taken out when they are deleted
std::unordered_map<lv_obj_t*, std::string>& widget_names();
// #368 (--check --usability): while remember_built() is on, every widget built is kept here with its JSON (without its
// children), where it is in its screen's JSON ("/children/2/children/0") and whether it came from the screen's
// template; taken out when it is deleted. build_path / building_template: where build_children is now.
struct BuiltWidget { json w; std::string path; bool from_template = false; };
bool& remember_built();
std::unordered_map<lv_obj_t*, BuiltWidget>& built_widgets();
std::vector<std::string>& build_path();
bool& building_template();
// A colour of obj was changed by a binding: the texts of the stale widgets around it are looked at again (review 5, Z4).
void stale_colours_changed(lv_obj_t* obj);
// The texts of a stale widget read 4.5 : 1 against what is behind them, as they are drawn (ui_binding.cpp). afresh:
// from the colours the widget has when it is not stale (after anything on the screen became stale or stopped being
// so); else only what came into the widget since (the rows of a recipe, a list that was built again).
void stale_readable(lv_obj_t* obj, bool afresh);

// Widget-level binding options set by build_widget() for the current widget (data displays).
struct BindOpts {
    bool        has_natural = false;      // overrides the per-widget default of "bind": "tag"
    BindKind    natural = BindKind::Text;
    bool        natural_two_way = false;  // also used for the "text" / "value" keys of the object form
    bool        commit_on_ready = false;
    bool        write_on_release = false; // slider / arc: written when the finger is lifted (#721)
    std::string format;                   // default "format" when the bind spec has none
    std::optional<double> vmin, vmax;
    AnimSpec*   anim = nullptr;           // add_binding(BindKind::Anim): whose "when" it is
};

enum class ActionKind { Goto, Back, Set, Toggle, Inc, Dec, Reload, Exit, Restart, Call, Script, Popup, Close };

struct Action {
    ActionKind  kind = ActionKind::Back;
    std::string screen, anim;
    std::string fn, arg;              // Call; Script: fn = script name, arg = inline code
    Tag*        tag = nullptr;
    Value       value;
    double      by = 1;
    RestartTarget restart = RestartTarget::Default;
    std::vector<std::pair<Tag*, Value>> sets;    // Popup: tags written before it opens
};

struct ActionList {
    std::vector<Action> actions;
    bool system_screen = false;       // a widget of the runtime's system settings screens (see touched_on_system_screen)
    bool login_screen = false;        // a widget of the runtime's login screen (see login_keys_allowed)
    bool release = false;             // "on_release": the OFF of a command that is ON while the widget is pressed
    bool repeat = false;              // "on_long_press_repeat": an inc / dec / toggle of a PLC tag waits for the one before (Q7-2)
    bool forced = false;              // ... it ran already for this press, when the widget was taken away (see Held)
    std::string feedback;             // ... the tag of its "held_feedback" (held_feedback.hpp; "" = none)
};

// A widget with "on_release" that is pressed now. Its "on_release" runs when the finger is lifted - and also when the
// widget is taken from under the finger: disabled ("bind.enabled", "level", a logout), hidden, deleted, its screen left,
// its popup closed, the screens reloaded, the runtime stopped. LVGL sends no RELEASED then, and the PLC kept the ON that
// "on_press" had written (review 4, S2 and S3).
struct Held {
    lv_obj_t*   obj;
    ActionList* list;
};

// "level": N on a widget: only users of that level may operate it. What the others get:
//   "level_deny": "disable" (default) | "hide" | "login" (looks normal, a touch opens the login screen)
struct AccessRule {
    enum class Deny { Disable, Hide, Login };
    lv_obj_t* obj = nullptr;
    int       level = 0;
    Deny      deny = Deny::Disable;
    bool      base_disabled = false, base_hidden = false;    // as the screen file says, without the rule
};

struct ChartCtx {
    struct Series { lv_chart_series_t* ser; Tag* tag; double scale; };
    lv_obj_t*           chart = nullptr;
    double              fine = 1;         // LVGL charts hold whole numbers: a narrow range (0 .. 6 bar) is drawn finer
    lv_timer_t*         timer = nullptr;
    std::vector<Series> series;

    void tick()
    {
        for(const Series& s : series) {
            const double v = std::clamp(s.tag->get_number() * s.scale * fine, -2.0e9, 2.0e9);
            lv_chart_set_next_value(chart, s.ser, static_cast<int32_t>(std::llround(v)));
        }
    }
};

struct Screen {
    std::string name;
    bool        shown = false;        // the screen on the display right now
    json        def;                  // its description, until the widgets are built (obj == nullptr)
    json        source;               // its description (for rebuild_all)
    std::string base_dir;
    std::vector<Binding*> bindings;   // of the widgets on this screen
    std::set<lv_obj_t*> stale_objs;   // the widgets that have the "stale" style (Ui::show_stale)
    unsigned stale_looks = 0;         // Ui::show_stale: every so many, the texts of the stale widgets are looked at again
    std::vector<std::pair<lv_obj_t*, std::vector<Tag*>>> own_tags;   // widgets that read device tags themselves (ui_shows_tags)
    int         level = 0;            // "level": minimum user level to see the screen
    lv_obj_t*   obj = nullptr;
    lv_obj_t*   keyboard = nullptr;   // optional on-screen keyboard
    bool        has_input = false;    // a field to type into: without a keyboard of its own the screen is given one (ensure_built)
    // The band of the keyboard (ui_input.cpp): the field's name, a box with what is typed, a close button (row 1), the
    // range or an error (row 2). A child of the screen, placed against the keyboard; made when the keyboard first opens.
    struct KbBand {
        lv_obj_t* obj = nullptr;
        lv_obj_t* name = nullptr;
        lv_obj_t* box = nullptr;      // a label: the field's text ("*" for a password), its selection, and ...
        lv_obj_t* cursor = nullptr;   // ... its cursor (a bar in the box)
        lv_obj_t* unit = nullptr;     // the field's unit, right of the box: typed is the number alone (#650)
        lv_obj_t* close = nullptr;
        lv_obj_t* line = nullptr;
        std::string error;            // band_error(): shown in red instead of the range until cleared
        int32_t   row_h = 36;         // the height of row 1 (the box: the field's font), ...
        int32_t   line_h = 18;        // ... of row 2
        bool      refresh = false;    // a look again is waiting (on_band_refresh)
    };
    KbBand*     kb_band = nullptr;    // (freed with its object)
    lv_obj_t*   kb_shade = nullptr;   // around the keyboard while it is open: dims the screen, takes the presses (ui_input.cpp)
    int32_t     kb_req_w = 0, kb_req_h = 0;   // the keyboard's size as the screen asks for it (may be "100%"), kept at the first use
    int32_t     kb_req_x = 0, kb_req_y = 0;   // ... its place and alignment (a keyboard near the field is moved: put back first)
    lv_align_t  kb_req_align = LV_ALIGN_DEFAULT;
    bool        kb_req_known = false;
    // "popup": true - shown over the current screen (action "popup"), never as a screen itself.
    // obj is then a box on `backdrop`, a full-size object on the top layer that takes every touch.
    bool        popup = false;
    lv_obj_t*   backdrop = nullptr;
};

// While no screen is shown at all (screens built for a test, or between unload and the first
// show) every widget is kept up to date.
extern bool s_some_screen_shown;

} // namespace ui_detail

// ================================================================ Ui::Impl

struct Ui::Impl {
    std::vector<std::unique_ptr<Screen>>     screens;
    int                                      current = -1;
    std::deque<int>                          history;
    std::vector<int>                         popups;      // open popups, the top one last

    void bring_up_to_date(Screen& scr)
    {
        for(Binding* b : scr.bindings) {
            if(!b->stale) continue;
            b->stale = false;
            b->on_tag_changed(b->tag->get(), nullptr);
        }
    }
    bool open_popup(const std::string& name);
    bool close_popup(const std::string& name);      // "" = the top one
    void close_all_popups() { while(!popups.empty()) close_popup(""); }
    std::vector<std::unique_ptr<Binding>>    bindings;
    std::vector<std::unique_ptr<ActionList>> action_lists;
    std::vector<std::unique_ptr<AccessRule>> access_rules;
    std::vector<std::unique_ptr<ChartCtx>>   charts;
    std::vector<std::unique_ptr<AnimSpec>>   anims;       // "animate" of the widgets
    void update_anims() { for(auto& a : anims) a->update(); }
    void parse_animate(lv_obj_t* obj, Widget wk, const json& w);
    std::vector<std::unique_ptr<std::string>>  owned_strings;  // textarea accepted_chars: LVGL stores the pointer only
    lv_group_t*   group = nullptr;
    bool          disabled_ready = false;
    lv_style_t    style_disabled{};   // visual feedback for LV_STATE_DISABLED (the theme has none for most widgets)
    lv_indev_t*   kb_indev = nullptr;
    AppCallbacks  app;
    std::string   base_dir;
    Screen*       building = nullptr;
    bool          system_touch = false;   // the actions of a system settings screen's widget are running
    bool          person_touch = false;   // the actions of any screen's widget are running (touched_by_person)
    bool          login_touch = false;    // the actions of a widget of the login screen are running (login_keys_allowed)
    int           detached = 0;           // actions without a widget are running: a schedule, a scan, a script's call()
    std::vector<Held> held;               // widgets with "on_release" that are pressed now
    static void on_held_event(lv_event_t* e);
    void force_release(size_t i, const char* why);
    int  release_all(const char* why);
    void check_held();                    // (a timer: the held widgets that cannot be operated any more)
    void held_changed(const ActionList& list);   // tells the alarms whether a widget with this feedback tag is held
    BindOpts      bind_opts;          // for the widget currently being built
    std::map<std::string, std::function<void(const std::string&)>> named_actions;

    Screen* find_screen(const std::string& name) const
    {
        for(auto& s : screens) if(s->name == name) return s.get();
        return nullptr;
    }

    // ---- events (LVGL -> C++) ----
    static void on_widget_value_changed(lv_event_t* e);     // (ui_binding.cpp)
    // ---- access ("level") ----
    const AccessRule* rule_of(lv_obj_t* obj) const
    {
        for(const auto& r : access_rules) if(r->obj == obj) return r.get();
        return nullptr;
    }
    bool denied(lv_obj_t* obj) const
    {
        const AccessRule* r = rule_of(obj);
        return r && !users().allowed(r->level);
    }
    // Before the widget itself sees the press: a user who may not operate it gets no click, no
    // drag, no edit; with "level_deny": "login" the login screen opens.
    static void on_access_press(lv_event_t* e);
    void parse_access(lv_obj_t* obj, const json& w);
    void ensure_built(Screen& scr);
    std::vector<json> template_layers(const Screen& scr, const json& def, bool quiet = false);   // build the widgets of a screen registered with add_screen()
    // sys.screen: the name of the screen shown (not the popups). Made before any screen is built,
    // so that bindings find it (a template's menu marks the screen it is on).
    static Tag* screen_tag()
    {
        Tag* t = tags().find("sys.screen");
        if(!t) { Value v = Value::string(""); t = tags().create("sys.screen", TagType::String, &v, false, 0, 0); }
        return t;
    }
    // The screen at `idx` becomes the one on the display: bring its widgets up to date with the
    // tags that changed while it was not shown.
    void set_shown(int idx);
    void apply_access(const AccessRule& r);
    static void on_action_event(lv_event_t* e);
    static void on_chart_timer(lv_timer_t* t) { static_cast<ChartCtx*>(lv_timer_get_user_data(t))->tick(); }
    // ---- text fields and the keyboard (ui_input.cpp) ----
    static void on_widget_cancel(lv_event_t* e);   // data display: discard the edit, show the tag again
    // Data display edit session, tracked with marks on the textarea (has_mark / set_mark).
    static void on_widget_focus(lv_event_t* e);
    static void on_widget_press(lv_event_t* e);
    static void on_widget_click(lv_event_t* e);
    static void on_widget_insert(lv_event_t* e);   // first key after select-all replaces the old text
    static void on_widget_edited(lv_event_t* e);   // any other change (e.g. backspace) just drops the selection
    static void on_widget_blur(lv_event_t* e);
    static void on_textarea_event(lv_event_t* e);
    static void size_keyboard(Screen* scr, bool number);
    static void place_keyboard(Screen* scr, lv_obj_t* ta);
    static void keep_clear(lv_obj_t* obj, const Screen* scr, lv_obj_t* ta, std::vector<lv_area_t>& out);
    static bool near_field(Screen* scr, lv_obj_t* ta);
    static Screen::KbBand* make_band(Screen* scr);
    static void style_band(Screen* scr, lv_obj_t* ta);         // the box in the field's font; the band's height
    static void put_band(Screen* scr);                         // against the keyboard, on its inner side
    static void show_band(Screen* scr, bool on);
    static void update_band(Screen* scr, lv_obj_t* ta);        // what the band says: the field's name, text, range
    static void band_error(Screen* scr, const std::string& text);   // a refusal in red; "" - back to the range / nothing
    static int32_t band_height(Screen* scr);                   // 0 before the band is made
    static void on_band_close(lv_event_t* e);
    static void on_keyboard_key(lv_event_t* e);                // after a key: the band follows the cursor
    static void on_band_refresh(void* scr);                    // after the press that opened it: the selection
    static void on_keyboard_done(lv_event_t* e);
    // The shade around an open keyboard: shown / hidden with it; a press on it discards what was typed (issue #385).
    static bool opens_keyboard(lv_obj_t* obj);
    static bool keyboard_open(const Screen* scr);
    static void keyboard_shade(Screen* scr, bool on);
    static void keyboard_discard(Screen* scr);
    static void keyboard_outside_press(lv_obj_t* obj, Screen* scr);   // obj (the backdrop of a popup) takes a press as the shade does
    static void on_shade_hit_test(lv_event_t* e);
    static void on_shade_pressed(lv_event_t* e);
    static void on_shade_draw(lv_event_t* e);

    // ---- bindings ----
    void parse_cmp(Binding& b, const json& spec);
    Binding* add_binding(lv_obj_t* obj, Widget wk, BindKind kind, const json& spec, bool two_way);
    void add_binding_inverted(lv_obj_t* obj, Widget wk, BindKind kind, const json& spec);
    void parse_bindings(lv_obj_t* obj, lv_obj_t* text_obj, Widget wk, const json& w);

    // ---- actions ----
    // only_writes: a release that was forced (Held) - what writes tags and the scripts, nothing that changes the screen
    void run_actions(const ActionList& list, bool only_writes = false);
    std::optional<Action> parse_action(const json& j);
    void parse_actions(lv_obj_t* obj, const json& w);

    // ---- widgets ----
    void build_chart(lv_obj_t* chart, const json& w);
    void apply_layout(lv_obj_t* obj, const json& w);
    void apply_common(lv_obj_t* obj, const json& w);
    void build_children(lv_obj_t* parent, const json& w);
    lv_obj_t* build_widget(lv_obj_t* parent, const json& w);

    bool show_screen(const std::string& name, const std::string& anim, bool replace = false);
};

} // namespace hml
