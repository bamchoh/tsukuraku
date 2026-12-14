// The screens of user management (users.hpp):
//   "__login"            pick a user, type the PIN on a keypad
//   System > Users       add / change / remove users on the device (a SettingsPage)
#include "system_i18n.hpp"
#include "project.hpp"
#include "scanner.hpp"
#include "system_settings.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "operation_log.hpp"
#include "util.hpp"

namespace hml {

namespace {

constexpr int kSlots = 16;              // users shown (the most there can be)

// ---- what the login screen shows; kept here, mirrored into the sys.login.* tags
struct LoginState {
    std::string user;                   // picked user
    std::string pin;                    // typed so far
    std::string message;
    int         lock_shown = 0;         // the seconds of the lock as they are on the screen (0: no lock is shown)
} s_login;

void set_tag(const std::string& name, TagType type, const Value& v)
{
    Tag* t = tags().find(name);
    if(!t) tags().create(name, type, &v, false, 0, 0);
    else t->set(v, nullptr);
}
void set_text(const std::string& name, const std::string& text) { set_tag(name, TagType::String, Value::string(text)); }
void set_flag(const std::string& name, bool on) { set_tag(name, TagType::Bool, Value::number(on ? 1 : 0, TagType::Bool)); }

std::string describe(const UserInfo& u) { return u.name + "  (" + users().level_name(u.level) + ")" + (u.has_card() ? "   " + sys_text("card") : std::string()); }

// The lock as the login screen says it: the time that is really left (each lock in a row is twice as long, up to an hour)
std::string lock_text(int seconds)
{
    if(seconds <= 60) return vformat("Locked. Try again in %d s.", seconds);
    return vformat("Locked. Try again in %d min %d s.", seconds / 60, seconds % 60);
}

void login_key(const std::string& key)
{
    Users& us = users();
    // (a locked user: the keys are shown as not usable - a press that comes all the same types nothing)
    if(key != "OK" && !s_login.user.empty() && us.locked_for(s_login.user) > 0) { s_login.pin.clear(); refresh_login_tags(); return; }
    if(key == "C") s_login.pin.clear();
    else if(key == "BS") { if(!s_login.pin.empty()) s_login.pin.pop_back(); }
    else if(key == "OK") {
        if(s_login.user.empty()) s_login.message = "Pick a user first.";
        else {
            int wait = 0;
            Users::LoginResult r = us.login(s_login.user, s_login.pin, &wait);
            s_login.pin.clear();
            if(r == Users::LoginResult::Ok) {
                if(us.level() < us.required()) s_login.message = "Logged in, but this needs " + us.level_name(us.required()) + " or higher.";
                else {
                    s_login.message.clear();
                    s_login.user.clear();
                    refresh_login_tags();
                    us.finish_login(true);
                    return;
                }
            }
            else if(r == Users::LoginResult::Locked) s_login.message.clear();      // (the lock is said by refresh_login_tags, with the time that is left now)
            else if(r == Users::LoginResult::WrongPin) {
                const int left = us.failures_left(s_login.user);
                s_login.message = left == 1 ? std::string("Wrong PIN. 1 more try.") : vformat("Wrong PIN. %d more tries.", left);
            }
            else s_login.message = "Unknown user.";
        }
    }
    else if(key.size() == 1 && key[0] >= '0' && key[0] <= '9') {
        if(s_login.pin.size() < 8) s_login.pin += key;
        s_login.message.clear();
    }
    refresh_login_tags();
}

} // namespace

void refresh_login_tags()
{
    Users& us = users();
    const auto& list = us.list();
    if(!s_login.user.empty() && std::none_of(list.begin(), list.end(), [](const UserInfo& u) { return iequals(u.name, s_login.user); })) s_login.user.clear();
    if(s_login.user.empty() && list.size() == 1) s_login.user = list[0].name;       // nothing to pick
    set_text("sys.login.user", s_login.user.empty() ? sys_text("Pick a user") : s_login.user);
    std::string mask;
    for(size_t i = 0; i < s_login.pin.size(); i++) mask += i ? " *" : "*";
    set_text("sys.login.pin", mask.empty() ? "PIN" : mask);
    // A locked user: said as soon as the user is chosen, counted down (login_tick), and gone when the lock is over -
    // the text was written once, at the press of OK, and stayed "60 s" for good (review 5 U1)
    const int locked = s_login.user.empty() ? 0 : us.locked_for(s_login.user);
    s_login.lock_shown = locked;
    set_flag("sys.login.locked", locked > 0);
    std::string msg = locked > 0 ? lock_text(locked) : s_login.message;
    if(msg.empty() && us.required() > 0 && us.level() < us.required()) msg = us.level_name(us.required()) + " or higher is needed.";
    set_text("sys.login.message", sys_text(msg));
    for(int i = 0; i < kSlots; i++) {
        bool used = static_cast<size_t>(i) < list.size();
        set_flag("sys.login.u" + std::to_string(i + 1) + "_used", used);
        set_text("sys.login.u" + std::to_string(i + 1), used ? list[static_cast<size_t>(i)].name : "");
    }
}

void reset_login_screen() { s_login = LoginState{}; }
void login_screen_say(const std::string& english)
{
    s_login.message = english;
    refresh_login_tags();
}
bool login_screen_touched() { return !s_login.user.empty() || !s_login.pin.empty() || !s_login.message.empty(); }

void login_tick()
{
    if(!users().enabled()) return;
    const int locked = s_login.user.empty() ? 0 : users().locked_for(s_login.user);
    if(locked != s_login.lock_shown) refresh_login_tags();
}

void register_user_actions()
{
    ui().register_action("user.login", [](const std::string&) {
        if(!users().enabled()) { HML_WARN("login: the project has no \"users\""); return; }
        s_login = LoginState{};
        users().request_login(0);
    });
    ui().register_action("user.logout", [](const std::string&) { users().logout(); refresh_login_tags(); });
    // (the keys of the login screen: for a person on that screen only - Ui::login_keys_allowed)
    static auto keys_refused = [](const char* what) {
        if(ui().login_keys_allowed()) return false;
        static bool said = false;                                // (a schedule may try every minute: said once)
        if(!said) {
            HML_WARN("login: '%s' refused: the keys of the login screen are pressed by a person on that screen only (not by a project's button, script, schedule or scan)", what);
            operation_log().record("system", "refused from the project", "login", what);
        }
        said = true;
        return true;
    };
    ui().register_action("user.select", [](const std::string& arg) {
        if(keys_refused("user.select")) return;
        int slot = std::atoi(arg.c_str());
        const auto& list = users().list();
        if(slot < 1 || static_cast<size_t>(slot) > list.size()) return;
        s_login.user = list[static_cast<size_t>(slot - 1)].name;
        s_login.pin.clear();
        s_login.message.clear();
        refresh_login_tags();
    });
    ui().register_action("user.key", [](const std::string& arg) { if(!keys_refused("user.key")) login_key(arg); });
    ui().register_action("user.cancel", [](const std::string&) {
        s_login = LoginState{};
        refresh_login_tags();
        users().finish_login(false);
    });
}

std::vector<json> login_screens(int width, int height)
{
    std::vector<json> out;
    if(!users().enabled()) return out;
    refresh_login_tags();
    // (480x320: the keys, the users and Back / Logout were 30 to 34 px high - about 5 mm on a 3.5 inch screen. On a small
    // screen the user and the PIN share a line, and the room goes to the keys: about 42 px at 480x320)
    // (review 3 U6: Back and Logout were 40 px high with 12 px text at 480x320 - now 48 px and 14 px, as on the system pages.
    // U7: on a wide display the screen is a column in the middle, as wide as the system pages, not stretched edge to edge)
    const bool compact = width < 600;
    const bool large = width >= 1100;
    const int header_h = compact ? 52 : large ? 68 : 56;
    const int button_h = std::max(48, header_h - 6);
    const int font = large ? 16 : 14;
    const int pad = compact ? 6 : 8, gap = compact ? 4 : 8;
    const int col_w = std::min(width, large ? 1040 : 880), col_x = (width - col_w) / 2;
    const int body_y = header_h + pad, body_h = height - header_h - 2 * pad;
    const int list_w = (col_w - 3 * pad) * 38 / 100, pad_w = col_w - 3 * pad - list_w;
    // (#730: the keys were 41 px high at 480x320 - two lines of message took them 17 px. Now the message is one line that
    // scrolls when it is longer, and the pad keeps 2 px above and below: 48 px)
    const int pad_ver = compact ? 2 : pad, row_gap = compact ? 2 : 6;
    // (the lines as high as the fonts make them: the project's font file is taller than the built-in one)
    auto line_h = [](int size, int dflt) {
        const json f = size;
        const lv_font_t* lf = lv_is_initialized() ? font_from_json(&f) : nullptr;
        return lf ? static_cast<int>(lv_font_get_line_height(lf)) : dflt;
    };
    const int msg_h = line_h(font, 17), user_h = line_h(16, 18);       // (the PIN's stars 16 px too: a Japanese font is taller)
    const int texts_h = compact ? user_h + msg_h + 2 * row_gap : 0;     // the user and PIN line, one line of message, their gaps
    const int key_w = (pad_w - 2 * pad - 2 * gap) / 3,
              key_h = compact ? std::clamp((body_h - 2 * pad_ver - texts_h - 3 * gap) / 4, 34, 50) : large ? 64 : 50;
    const char* bg = "#141a22";
    const char* card = "#1b2430";
    auto call = [](const char* fn, const std::string& arg = "") { return json{ { "action", "call" }, { "fn", fn }, { "arg", arg } }; };
    // The place of the runtime's sign ("No connection" ..., badge.hpp): beside the title, where nothing is - in the
    // corner of the display it lay over the title and Logout. (The title is in the middle: about as wide as its
    // characters, a kana or kanji as wide as the font is high.)
    const int title_font = compact ? 18 : large ? 24 : 20;
    const std::string title = sys_text("Login");
    int title_w = 0;
    for(const char ch : title) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if((c & 0xC0) != 0x80) title_w += c >= 0xE3 ? title_font : title_font * 6 / 10;
    }
    const int sign_w = compact ? 44 : 48;

    json names = json::array();
    for(int i = 1; i <= kSlots; i++) {
        names.push_back(json{ { "type", "button" }, { "w", "100%" }, { "h", 48 },
                              { "bind", { { "text", "sys.login.u" + std::to_string(i) }, { "visible", "sys.login.u" + std::to_string(i) + "_used" } } },
                              { "style", { { "bg_color", "#2c3e50" } } }, { "style_label", { { "font", font + 2 } } },
                              { "on_click", call("user.select", std::to_string(i)) } });
    }
    json keys = json::array();
    for(const char* k : { "1", "2", "3", "4", "5", "6", "7", "8", "9", "C", "0", "OK" }) {
        const std::string key = k;
        const char* color = key == "OK" ? "#2e7d32" : key == "C" ? "#455a64" : "#2c3e50";
        keys.push_back(json{ { "type", "button" }, { "text", key }, { "w", key_w }, { "h", key_h }, { "style", { { "bg_color", color } } },
                             { "style_label", { { "font", compact ? 18 : 22 } } }, { "bind", { { "disabled", "sys.login.locked" } } },
                             { "on_click", call("user.key", key) } });
    }
    out.push_back(json{
        { "name", "__login" }, { "scrollable", false }, { "style", { { "bg_color", bg }, { "pad", 0 } } },
        { "children", json::array({
            json{ { "type", "panel" }, { "x", 0 }, { "y", 0 }, { "w", "100%" }, { "h", header_h }, { "scrollable", false },
                  { "style", { { "bg_color", "#1f2a38" }, { "radius", 0 }, { "border_width", 0 }, { "pad_left", col_x + 8 }, { "pad_right", col_x + 8 }, { "pad_top", 0 }, { "pad_bottom", 0 } } },
                  { "children", json::array({
                      json{ { "type", "button" }, { "align", "left_mid" }, { "text", sys_text("< Back") }, { "h", button_h }, { "style", { { "pad_left", 16 }, { "pad_right", 16 } } },
                            { "style_label", { { "font", font + 2 } } }, { "on_click", call("user.cancel") } },
                      json{ { "type", "label" }, { "align", "center" }, { "text", title }, { "style", { { "font", title_font }, { "text_color", "#ffffff" } } } },
                      json{ { "type", "panel" }, { "__badge_slot", true }, { "align", "center" }, { "x", title_w / 2 + 10 + sign_w / 2 }, { "w", sign_w }, { "h", button_h },
                            { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "radius", 0 }, { "pad", 0 } } } },
                      json{ { "type", "button" }, { "align", "right_mid" }, { "text", sys_text("Logout") }, { "h", button_h }, { "style", { { "bg_color", "#c62828" }, { "pad_left", 16 }, { "pad_right", 16 } } },
                            { "style_label", { { "font", font + 2 } } }, { "bind", { { "visible", "sys.user.logged_in" } } }, { "on_click", call("user.logout") } },
                  }) } },
            json{ { "type", "panel" }, { "x", col_x + pad }, { "y", body_y }, { "w", list_w }, { "h", body_h }, { "flex", "column" }, { "scrollbar", "auto" },
                  { "style", { { "bg_color", card }, { "radius", 8 }, { "border_width", 0 }, { "pad", 6 }, { "pad_row", gap } } }, { "children", names } },
            json{ { "type", "panel" }, { "x", col_x + 2 * pad + list_w }, { "y", body_y }, { "w", pad_w }, { "h", body_h }, { "flex", "column" }, { "flex_cross", "center" },
                  { "flex_main", compact ? "start" : "center" },
                  { "scrollable", false }, { "style", { { "bg_color", card }, { "radius", 8 }, { "border_width", 0 }, { "pad_left", pad }, { "pad_right", pad }, { "pad_top", pad_ver }, { "pad_bottom", pad_ver }, { "pad_row", row_gap } } },
                  { "children", compact ? json::array({
                      json{ { "type", "panel" }, { "w", "100%" }, { "h", "content" }, { "flex", "row" }, { "flex_main", "center" }, { "flex_cross", "center" }, { "scrollable", false },
                            { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_column", 12 } } },
                            { "children", json::array({
                                json{ { "type", "label" }, { "bind", { { "text", "sys.login.user" } } }, { "style", { { "font", 16 }, { "text_color", "#ffffff" } } } },
                                json{ { "type", "label" }, { "bind", { { "text", "sys.login.pin" } } }, { "style", { { "font", 16 }, { "text_color", "#90caf9" } } } },
                            }) } },
                      json{ { "type", "label" }, { "w", "100%" }, { "h", msg_h }, { "long_mode", "scroll" }, { "bind", { { "text", "sys.login.message" } } },
                            { "style", { { "font", font }, { "text_color", "#ffc107" }, { "text_align", "center" } } } },
                      json{ { "type", "panel" }, { "w", "100%" }, { "h", "content" }, { "flex", "row_wrap" }, { "scrollable", false },
                            { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_column", gap }, { "pad_row", gap } } }, { "children", keys } },
                  }) : json::array({
                      json{ { "type", "label" }, { "bind", { { "text", "sys.login.user" } } }, { "style", { { "font", 20 }, { "text_color", "#ffffff" } } } },
                      json{ { "type", "label" }, { "bind", { { "text", "sys.login.pin" } } }, { "style", { { "font", 26 }, { "text_color", "#90caf9" } } } },
                      json{ { "type", "label" }, { "w", "100%" }, { "long_mode", "wrap" }, { "bind", { { "text", "sys.login.message" } } },
                            { "style", { { "font", font }, { "text_color", "#ffc107" }, { "text_align", "center" } } } },
                      json{ { "type", "panel" }, { "w", "100%" }, { "h", "content" }, { "flex", "row_wrap" }, { "scrollable", false },
                            { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_column", gap }, { "pad_row", gap } } }, { "children", keys } },
                  }) } },
        }) },
    });
    if(system_settings().light()) for(json& scr : out) system_light_palette(scr);
    return out;
}

// ================================================================ System > Users

namespace {

class UsersPage final : public SettingsPage {
public:
    std::string id() const override { return "users"; }
    std::string title() const override { return "Users"; }
    bool has_apply() const override { return false; }

    std::vector<SettingField> fields() override
    {
        Users& us = users();
        std::vector<SettingField> out;
        auto info = [&](const std::string& key, const std::string& value) {
            SettingField f; f.key = key; f.label = key; f.type = SettingField::Type::Info; f.value = value; out.push_back(f);
        };
        auto flag = [&](const std::string& key, bool on) {
            SettingField f; f.key = key; f.label = key; f.type = SettingField::Type::Bool; f.value = on ? "1" : "0"; out.push_back(f);
        };
        // the form: its values are what the operator typed, not state of ours
        SettingField name; name.key = "name"; name.label = "name"; name.type = SettingField::Type::Text; name.value = form_name_; out.push_back(name);
        SettingField level; level.key = "level"; level.label = "level"; level.type = SettingField::Type::Select; level.options = us.level_names();
        level.value = us.level_name(form_level_ >= 1 ? form_level_ : 1); out.push_back(level);
        SettingField pin; pin.key = "pin"; pin.label = "pin"; pin.type = SettingField::Type::Text; pin.password = true; pin.value = ""; out.push_back(pin);
        pin.key = pin.label = "pin2"; out.push_back(pin);         // the new PIN a second time: it is typed blind

        const auto& list = us.list();
        const UserInfo* del = nullptr;
        for(const UserInfo& u : list) if(iequals(u.name, confirm_)) del = &u;
        if(!del) confirm_.clear();
        flag("confirm", del != nullptr);
        info("confirm_text", del ? sys_text("Delete the user '" + del->name + "'?") + first_edit_note() : "");
        flag("ask", !ask_text_.empty());                          // the question before a save (pending_)
        info("ask_text", ask_text_);
        info("count", sys_text(vformat(list.size() == 1 ? "%d user%s" : "%d users%s", static_cast<int>(list.size()), us.local_list() ? ", edited on this device" : ", as defined in the project")) +
                      (selected_.empty() && !list.empty() ? "\n" + sys_text("Tap a user to change or delete it.") : std::string()));
        bool chosen = false;
        for(int i = 0; i < kSlots; i++) {
            bool used = static_cast<size_t>(i) < list.size();
            const bool sel = used && !selected_.empty() && iequals(list[static_cast<size_t>(i)].name, selected_);
            chosen = chosen || sel;
            flag("k" + std::to_string(i + 1) + "_used", used);
            flag("k" + std::to_string(i + 1) + "_sel", sel);
            info("k" + std::to_string(i + 1), used ? describe(list[static_cast<size_t>(i)]) : "");
        }
        if(!chosen) selected_.clear();
        flag("has_sel", chosen);                                  // the bar at the bottom: Delete
        return out;
    }

    std::string apply(const std::map<std::string, std::string>&) override { return ""; }

    void command(const std::string& cmd, const std::string& arg) override
    {
        Users& us = users();
        std::string msg;
        auto tag_text = [&](const char* key) { Tag* t = tags().find(SystemSettings::tag_name(id(), key)); return t ? t->get().format() : std::string(); };
        if(cmd == "save") {                                       // add a user, or change the one with this name
            std::string name = tag_text("name"), pin = tag_text("pin"), pin2 = tag_text("pin2");
            Tag* lt = tags().find(SystemSettings::tag_name(id(), "level"));
            int level = lt ? static_cast<int>(lt->get_number()) + 1 : 1;      // the dropdown's index
            form_name_ = name; form_level_ = level;               // keep what was typed (a PIN is never left in its field)
            pending_ = Pending{};
            ask_text_.clear();
            // A PIN is typed blind: one slip, and nobody knows the PIN that was saved - and for the only user who may
            // open the system settings there is no way back on the device. So it is typed twice (review 5 U4).
            if(pin != pin2) msg = pin2.empty() ? "Type the new PIN a second time, under Again: it is not shown while it is typed." : "The two PINs are not the same. Type the new PIN twice.";
            else if(msg = us.user_problem(name, level, pin); msg.empty()) {
                const bool existed = find(name) != nullptr;
                const bool opens_system = !pin.empty() && us.system_level() > 0 && level >= us.system_level();
                if(opens_system) ask_text_ = sys_text(existed ? "Change the PIN of '" + name + "'?" : "Add '" + name + "' with this PIN?") + "\n" +
                                             sys_text("You will need this PIN to open the system settings.");
                const std::string note = first_edit_note();
                if(ask_text_.empty() && !note.empty()) ask_text_ = sys_text(existed ? "Change '" + name + "'?" : "Add '" + name + "'?");
                ask_text_ += note;
                if(ask_text_.empty()) msg = save(name, level, pin);
                else pending_ = Pending{ name, level, pin };
            }
        }
        else if(cmd == "save_yes") {
            if(!pending_.name.empty()) msg = save(pending_.name, pending_.level, pending_.pin);
            pending_ = Pending{};
            ask_text_.clear();
        }
        else if(cmd == "save_no") {
            if(!pending_.name.empty()) msg = "Nothing was changed.";
            pending_ = Pending{};
            ask_text_.clear();
        }
        else if(cmd == "edit") {                                  // a row was touched: put it into the form
            int slot = std::atoi(arg.c_str());
            if(slot >= 1 && static_cast<size_t>(slot) <= us.list().size()) {
                const UserInfo& u = us.list()[static_cast<size_t>(slot - 1)];
                form_name_ = u.name;
                form_level_ = u.level;
                selected_ = u.name;                               // (and it is the one Delete below is about)
                msg = "Change the level, or type a new PIN twice, then press Save. An empty PIN keeps the old one.";
            }
        }
        else if(cmd == "delete") {                                // the user chosen, or the row given
            int slot = std::atoi(arg.c_str());
            if(arg.empty()) confirm_ = selected_;
            else if(slot >= 1 && static_cast<size_t>(slot) <= us.list().size()) confirm_ = us.list()[static_cast<size_t>(slot - 1)].name;
            if(confirm_.empty()) msg = "First tap a user in the list.";
        }
        else if(cmd == "delete_yes") {
            if(!confirm_.empty()) { msg = us.remove_user(confirm_); if(msg.empty()) msg = "'" + confirm_ + "' deleted."; }
            confirm_.clear();
        }
        else if(cmd == "delete_no") confirm_.clear();
        else if(cmd == "card") {                                  // the next card read becomes the chosen user's
            if(selected_.empty()) msg = "First tap a user in the list.";
            else if(!scanner().enabled()) msg = "No card reader is set up in the project (scanner).";
            else {
                us.await_card(selected_);
                msg = sys_text("Hold the card of '" + selected_ + "' to the reader (within 30 s).") + first_edit_note();
                if(const UserInfo* u = find(selected_); u && u->level > us.card_max_level())
                    msg += "\n" + sys_text(vformat("Its level is above %d: the card alone will not log it in (the PIN will).", us.card_max_level()));
            }
        }
        else if(cmd == "uncard") {
            if(selected_.empty()) msg = "First tap a user in the list.";
            else { msg = us.set_card(selected_, ""); if(msg.empty()) msg = "'" + selected_ + "' has no card now."; }
        }
        else HML_WARN("system: users: unknown command '%s'", cmd.c_str());
        if(Tag* t = tags().find(SystemSettings::tag_name(id(), "status"))) t->set_string(msg, nullptr);
    }

    bool picks_row(const std::string& cmd) const override { return cmd == "edit"; }
    json custom_rows(bool compact, int font) const override
    {
        const char* muted = "#9fb3c8";
        auto tag = [&](const std::string& key) { return SystemSettings::tag_name(id(), key); };
        auto call = [&](const std::string& cmd) { return json{ { "action", "call" }, { "fn", "system.do" }, { "arg", id() + ":" + cmd } }; };
        auto label = [&](const char* text) {
            return json{ { "type", "label" }, { "text", text }, { "w", compact ? 44 : 60 }, { "style", { { "font", font }, { "text_color", muted } } } };
        };
        auto row = [&](json children) {
            return json{ { "type", "panel" }, { "w", "100%" }, { "h", "content" }, { "flex", "row" }, { "flex_cross", "center" }, { "scrollable", false },
                         { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_column", 6 } } }, { "children", std::move(children) } };
        };

        json rows = json::array();
        rows.push_back(row(json::array({
            label("Name"),
            json{ { "type", "text_display" }, { "input", true }, { "flex_grow", 1 }, { "max_length", 16 }, { "bind", tag("name") }, { "style", { { "font", font }, { "pad", 6 } } } },
            label("Level"),
            json{ { "type", "dropdown" }, { "options", users().level_names() }, { "w", compact ? 120 : 170 }, { "bind", tag("level") }, { "style", { { "font", font } } } },
        })));
        rows.push_back(row(json::array({
            label("PIN"),
            json{ { "type", "password_display" }, { "input", true }, { "flex_grow", 1 }, { "max_length", 8 }, { "accepted_chars", "0123456789" }, { "bind", tag("pin") },
                  { "style", { { "font", font }, { "pad", 6 } } } },
            label("Again"),
            json{ { "type", "password_display" }, { "input", true }, { "flex_grow", 1 }, { "max_length", 8 }, { "accepted_chars", "0123456789" }, { "bind", tag("pin2") },
                  { "style", { { "font", font }, { "pad", 6 } } } },
        })));
        rows.push_back(json{ { "type", "label" }, { "w", "100%" }, { "bind", { { "text", tag("count") } } }, { "style", { { "font", font }, { "text_color", muted } } } });
        // a user: press its row to put it into the form (and to choose it for Delete below)
        for(int i = 1; i <= kSlots; i++) {
            const std::string n = std::to_string(i);
            json r = row(json::array({
                json{ { "type", "label" }, { "flex_grow", 1 }, { "long_mode", "dots" }, { "bind", { { "text", tag("k" + n) } } },
                      { "style", { { "font", font + 2 }, { "text_color", "#ffffff" } } } },
            }));
            r["bind"] = { { "visible", tag("k" + n + "_used") }, { "bg_color", { { "tag", tag("k" + n + "_sel") }, { "map", { { "true", "#2f4a6b" }, { "default", "#222d3b" } } } } } };
            r["on_click"] = call("edit:" + n);
            rows.push_back(std::move(r));
        }
        return rows;
    }

    std::vector<PageAction> actions() const override
    {
        return { { "Save", "save", PageAction::Kind::Primary, "", "" }, { "Register card", "card", PageAction::Kind::Neutral, "", "" },
                 { "Remove card", "uncard", PageAction::Kind::Neutral, "", "" }, { "Delete", "delete", PageAction::Kind::Danger, "", "" } };
    }
    std::vector<PageDialog> dialogs() const override
    {
        return { { "confirm", "confirm_text", { "Delete", "delete_yes", PageAction::Kind::Danger, "", "" }, { "Cancel", "delete_no", PageAction::Kind::Neutral, "", "" }, false },
                 { "ask", "ask_text", { "Save", "save_yes", PageAction::Kind::Primary, "", "" }, { "Cancel", "save_no", PageAction::Kind::Neutral, "", "" }, true } };
    }

private:
    static const UserInfo* find(const std::string& name)
    {
        for(const UserInfo& u : users().list()) if(iequals(u.name, name)) return &u;
        return nullptr;
    }
    // The first change on the device makes the device use its own list of users from then on (README): said at that
    // moment, before it is saved - not found out after the next deploy. "" once the device has its own list.
    static std::string first_edit_note()
    {
        if(users().local_list()) return "";
        return "\n" + sys_text("From now on this device keeps its own list of users: the users of a project that is sent later are not used.");
    }
    std::string save(const std::string& name, int level, const std::string& pin)
    {
        const bool existed = find(name) != nullptr;
        std::string msg = users().set_user(name, level, pin);
        if(msg.empty()) { msg = existed ? "'" + name + "' changed." : "'" + name + "' added."; form_name_.clear(); form_level_ = 1; }
        return msg;
    }
    struct Pending { std::string name; int level = 1; std::string pin; };
    Pending     pending_;           // what Save asked about, waiting for the answer
    std::string ask_text_;          // ... and the question (in the language shown)
    std::string form_name_;
    int         form_level_ = 1;
    std::string selected_;          // the user chosen on the page (its row was pressed)
    std::string confirm_;           // user waiting for "Delete?" confirmation
};

} // namespace

std::unique_ptr<SettingsPage> make_users_page()
{
    if(!users().enabled()) return nullptr;
    return std::make_unique<UsersPage>();
}

} // namespace hml
