// UI loader: builds LVGL screens from JSON and wires widgets to the tag store.
// See README.md for the screen file format.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "lvgl.h"
#include "jsonutil.hpp"

namespace hml {

class Tag;

// "restart" action: Default = reboot the machine on the Linux console backends, restart the
// application on the PC (SDL) backend; App / System force one or the other.
enum class RestartTarget { Default, App, System };

struct AppCallbacks {
    std::function<void()> request_reload;
    std::function<void()> request_exit;
    std::function<void(RestartTarget)> request_restart;
};

class Ui {
public:
    Ui();
    ~Ui();

    void init(lv_indev_t* keyboard_indev, AppCallbacks cb);

    // Build a screen from its JSON description. base_dir resolves relative asset paths.
    lv_obj_t* build_screen(const json& screen, const std::string& base_dir);
    // Register a screen without building its widgets yet: it is built when it is first shown,
    // or by build_pending(). A project with many screens can show its first one at once.
    bool add_screen(const json& screen, const std::string& base_dir);
    // After the screens of a project are registered: a screen that would be built with more than kMaxScreenWidgets
    // widgets once those of its "template" (and of the template's template ...) are added is taken out again, as
    // add_screen refuses one that has that many by itself - what is built counts, not what the file holds (review 5,
    // FR12: 27 000 widgets a screen were built through a template). Said in the log. Returns their names.
    std::vector<std::string> drop_overfull_screens();
    // Build up to `max` of the screens that are still waiting; returns how many are left.
    size_t build_pending(size_t max = 1);

    // Delete every screen built so far, free bindings, drop the UI tag subscriptions.
    void unload_all();
    // The "on_release" of every widget that is pressed now runs (what writes tags, and scripts): before the runtime
    // stops or the screens are built again - the finger is still down, and nothing would switch the command off.
    // Returns how many ran.
    int release_held(const char* why);
    // Delete every screen and register them again from their descriptions (built when shown,
    // like after add_screen): texts in another language. No screen is shown afterwards.
    void rebuild_all();
    // The theme of the project is light (or dark): how what cannot be pressed is shown follows.
    void set_light_theme(bool light);

    // Named actions for { "action": "call", "fn": "<name>", "arg": "..." }. Registering a name again replaces it.
    // Values a PLC / device gives (tags a driver reads) are drawn greyed while offline() says their driver is not connected:
    // an old value is not taken for the present one (comm_watch.hpp calls it).
    void show_stale(const std::function<bool(const Tag&)>& offline);
    // A band at the top of the display for a few seconds (one at a time): what happened that nobody pressed (#729: an
    // automatic logout closed the keyboard or the question that was open)
    void flash(const std::string& text, uint32_t ms = 5000);
    void register_action(const std::string& name, std::function<void(const std::string& arg)> fn);
    bool call_action(const std::string& name, const std::string& arg);   // false if the name is unknown
    std::vector<std::string> action_names() const;                       // every name registered (tests walk them)
    // True only while the actions of a widget of the runtime's own system settings screens run - a person pressed
    // it there. Not for project screens, scripts or schedules: what a project can do must not include pressing the
    // device's own security buttons (accept a designer, install a runtime ...).
    bool touched_on_system_screen() const;
    // A widget that writes its tag by itself (datetime_input) does it in here: for a widget of a system settings
    // screen the write counts as such a touch, as the widgets with a binding do (ui_binding.cpp).
    void widget_writes(lv_obj_t* obj, const std::function<void()>& write);
    // A person's touch on any screen (a widget's event is running) - not a script on a timer, a schedule, the start
    bool touched_by_person() const;
    // The keys of the login screen ("user.key", "user.select") are pressed by a person on that screen only: true while
    // the actions of one of its widgets run (and for the runtime's own code, outside any action list). Not for a
    // widget of a project's screen, a script, a schedule or the scanner's "on_scan": they could type PINs - try them
    // all, or lock every user out - with nobody at the device.
    bool login_keys_allowed() const;
    bool call_action_from_script(const std::string& name, const std::string& arg);   // call_action, never as such a touch
    // Run actions written as in a screen file ("on_click": one action or a list), without a
    // widget: a schedule. Returns how many were run (an action that names an unknown tag or
    // screen is left out, with a warning).
    int run_actions(const json& actions);

    // A screen with "level" that the current user may not see is not shown: the login screen
    // comes up instead and continues to it after a login (false is returned).
    // replace: the screen being left is not added to the history ("back" skips it).
    bool show_screen(const std::string& name, const std::string& anim, bool replace = false);
    // Another definition for a screen that is there (the system screens in another language):
    // used by the next rebuild_all(). False when there is no such screen.
    bool replace_source(const json& screen);
    bool back();                                              // in a popup: closes it
    void clear_history();
    // Popups: screens with "popup": true, shown over the current screen until closed (or until
    // the screen changes). close_popup("") closes the top one. False if nothing happened.
    bool open_popup(const std::string& name);
    bool close_popup(const std::string& name = "");
    std::vector<std::string> open_popups() const;             // bottom first
    int  screen_level(const std::string& name) const;        // the screen's "level" (0 = none / unknown screen)
    // Apply the "level" of the widgets (disable / hide) for the current user; users.cpp calls
    // it whenever the user changes.
    void refresh_access();
    // May the user who is logged in operate this widget? Looks at "level" of the widget and of
    // what it is in. For widgets made of several parts (a part asks for the whole). With
    // ask_login a rule with "level_deny": "login" opens the login screen.
    bool operable(lv_obj_t* obj, bool ask_login = false);
    std::optional<std::string> current_screen() const;
    // The widgets of this "name" that are shown now - on the current screen or on an open popup, nothing they are in
    // hidden (a scenario's press: scenario.hpp).
    std::vector<lv_obj_t*> named_widgets(const std::string& name) const;
    // A screen (or popup) of that name is there; *popup: it is a popup
    bool has_screen(const std::string& name, bool* popup = nullptr) const;
    std::string widget_name(lv_obj_t* obj) const;             // its "name" ("" = none)
    // What the action "restart" does (a system page that replaced the project asks for it).
    void request_restart(RestartTarget what);
    // Navigation history as screen names (oldest first), e.g. to survive a rebuild of the screens.
    std::vector<std::string> history() const;
    void set_history(const std::vector<std::string>& names);   // unknown names are skipped
    size_t screen_count() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    friend void ui_shows_tags(lv_obj_t* widget, const std::vector<Tag*>& shown);
    friend class UsabilityPass;
};

Ui& ui();

// The tags that the actions of an event ("on_release": one action or a list) write - set / toggle / inc / dec and the
// "set" of a popup - added to `tags`. False: they may write others that cannot be told from them (a script, a
// template's "${...}"). (Project: the lasting "Not sent" sign of a tag no held button writes any more goes - driver.hpp)
bool action_writes(const json& actions, std::vector<std::string>& tags);

// A widget that reads its tags by itself (a chart, a trend, a table, a date / time input ...; not through "bind") tells
// here which ones it shows, while it is built: it is greyed as the widgets with a binding are while the device of one
// of them is away or gives no value for it (Ui::show_stale). Tags no driver reads are left out. nullptr entries are fine.
void ui_shows_tags(lv_obj_t* widget, const std::vector<Tag*>& shown);
void ui_shows_tags(lv_obj_t* widget, const std::vector<std::string>& tag_names);

// Helpers shared with the project loader
lv_color_t       parse_color(const std::string& s, lv_color_t dflt);   // "#rgb", "#rrggbb", palette names
bool             color_valid(const std::string& s);                    // would parse_color take it ("" too: the default)
const lv_font_t* font_from_json(const json* v);                        // 16 or "montserrat_16"
// The project's font file (TTF / OTF, see texts.hpp): every size is made from it. "" = built-in.
void             set_font_file(const std::string& path);
// The fonts of an earlier file (set_font_file) that nothing in LVGL uses any more - no theme, no object of a screen or a
// layer - are freed and their file closed. Called when the screens are deleted (Ui::unload_all) and the theme changes.
void             fonts_release_unused();
size_t           fonts_kept();                                         // of an earlier file, still used (open)
// At the end of the runtime (before lv_deinit, after the screens went): no font file stays open - a restart re-executes
// the program, and the file of the font would be open in it still (a font replaced by a deploy).
void             fonts_close();
bool             has_font_file();
const lv_font_t* font_of_size(int size);                               // nullptr without a font file
int              font_size_of(const lv_font_t* f);                     // its size in px (0: not one of ours)
// The font with every digit as wide as the widest (a counting number does not shift sideways); the same font elsewhere.
const lv_font_t* tabular_font(const lv_font_t* f);
// Has the project's font file every character of this text (UTF-8)? False without a font file.
// (It only looks at the table of the file: no font is made, so it can be asked while loading.)
bool             font_file_has(const std::string& text);
// The words on the two keys of the keyboard that end typing ("Close" / "OK", or 閉じる / 確定).
// The keyboard follows the theme of the project: light keys for a light theme. Set before the screens are built.
void             set_keyboard_light(bool light);
const char*      keyboard_done_text();
// The keys of a keyboard that no screen made (the dialog of the recipe table): the layouts, the OK / Clear / shift keys and their look, as on
// a screen - but no band. Before its mode is set.
void             keyboard_attach(lv_obj_t* kb);
// The key that leads to the letters with accents ("äé"), or "" when the keyboard has none
// (the font of the project lacks them).
const char*      keyboard_accents_text();
// The band of a screen's keyboard (the field's name, a box with what is typed, a close button, the range or an error):
// its object, nullptr before the keyboard first opened; and what it says - part 0 the name, 1 the box, 2 the line, 3 the unit beside the box.
lv_obj_t*        keyboard_band(lv_obj_t* kb);
std::string      keyboard_band_text(lv_obj_t* kb, int part);
// Does this text field of a screen take numbers (numeric_display)? Its keyboard is the number pad.
bool             ui_number_pad(lv_obj_t* textarea);
// An image file of the project for lv_image_set_src ("A:..."), or nullptr (a warning says why: outside the project,
// missing, not an image, too large). own_size: a JPEG / BMP, which is shown in its own size (no scaling).
const char* ui_image_src(const std::string& base_dir, const std::string& src, bool* own_size = nullptr);

} // namespace hml
