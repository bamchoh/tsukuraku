// User management: who is logged in, and with which level.
//
//   "users": {
//     "levels": ["Operator", "Maintenance", "Admin"],     // names of level 1, 2, 3 (0 = nobody logged in)
//     "list": [ { "name": "op", "level": 1, "pin": "1111" },
//               { "name": "admin", "level": 3, "pin_hash": "pbkdf2-sha256$<rounds>$<salt>$<hash>" } ],
//     "auto_logout_s": 300,      // log out after this long without input (0 = never)
//     "max_failures": 5,         // wrong PINs in a row before the user is locked ...
//     "lock_s": 60,              // ... for this long
//     "system_level": 3,         // level needed for the system settings screens (default: the highest)
//     "card_max_level": 2        // the highest level a card alone logs in (default: one below system_level)
//   }
//
// A card (a card reader that types like a keyboard, scanner.hpp) logs its user in, up to card_max_level; a user above it
// logs in with the PIN. A card is registered on the device (System > Users > Register card) or written in the list
// ("card": "<number>" or "card_hash"); only a salted hash of its number is kept, like the PIN's.
//
// How a PIN or a card number is kept ("pin_hash", "card_hash"): PBKDF2-HMAC-SHA256 with a salt,
// "pbkdf2-sha256$<rounds>$<salt>$<64 hex>" - slow on purpose: a PIN has 4 to 8 digits, and whoever gets the file
// should not find it by trying them all in a moment. The form up to 0.8 ("<salt>$<64 hex>", one SHA-256 of
// "<salt>:<pin>") is still read: such a user logs in as before, and where the list is the device's own
// (project.local.json) the hash is written anew, in the slow form, at the next login that succeeds.
//
// Wrong PINs in a row and a running lock are kept in the device's data folder (device_state.hpp: login_locks.json),
// not in the project: a restart or a reload gives no new tries.
//
// A user has a name, a level and a PIN (digits). Screens and widgets ask for a minimum level
// ("level": 2 in their JSON, see ui_action.cpp); the system settings screens ask for system_level.
// Without a "users" section nothing is restricted.
//
// The list can also be edited on the device (System > Users). Such a change is stored in
// project.local.json ("users": { "list": [...] }) and then replaces the project's list on
// that device: a deploy does not undo it.
//
// Tags for screens: sys.user.name, sys.user.level, sys.user.level_name, sys.user.logged_in.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "access.hpp"
#include "jsonutil.hpp"

namespace hml {

class Users {
public:
    enum class LoginResult { Ok, WrongPin, UnknownUser, Locked };

    // section = "users" of project.json (nullptr = feature off); local = "users" of
    // project.local.json (nullptr = none); store = path of project.local.json for device edits.
    void load(const json* section, const json* local, const std::string& store);
    void clear();

    bool enabled() const { return enabled_; }
    int  level() const { return level_; }                     // 0 = nobody logged in
    // May the current user do something that asks for `required`? (always, without user management)
    bool allowed(int required) const { return !enabled_ || required <= level_; }
    const std::string& name() const { return name_; }         // "" = nobody
    int  max_level() const { return static_cast<int>(level_names_.size()); }
    // A level's name; "@ID" of texts in "levels" is resolved, in the language shown now. "" for 0.
    std::string level_name(int level) const;
    std::vector<std::string> level_names() const;
    void update_tags();                                       // also after the language changed
    int  system_level() const { return enabled_ ? system_level_ : 0; }
    const std::vector<UserInfo>& list() const { return list_; }
    bool local_list() const { return local_; }                // the list comes from project.local.json

    // wait_s: seconds until the user may try again (Locked)
    LoginResult login(const std::string& name, const std::string& pin, int* wait_s = nullptr);
    void logout(const char* reason = "logout");
    // A code a reader read: the card of a user logs that user in (and ends a login screen). NotACard: no user has it -
    // it is an ordinary scan. TooHigh: the user's level is above card_max_level (the PIN is needed).
    enum class CardResult { NotACard, Ok, TooHigh };
    CardResult login_card(const std::string& code);
    // Codes that are nobody's card are braked (review 5 SEC4: any number of them could be tried, without a trace).
    // The device cannot tell a wrong card from a barcode - both come from a reader, and a code that is no card is an
    // ordinary scan - so nothing is locked: a station that scans barcodes would lock its own card login, and whoever
    // waves a wrong card would keep the others out. Instead: kCardFree such codes are looked at at once; after that
    // one every kCardEveryMs (the reader's codes wait in the scanner meanwhile, in their order - a card too; the PIN
    // logs in as always). A card that logs in gives nothing back: somebody with a card of their own would try others
    // between two scans of it. That the brake came on is written to the operation log and security.log, with how
    // many codes - never a code.
    static constexpr int kCardFree = 20, kCardEveryMs = 2000;
    bool card_check_ready();                                  // may the next code be looked at now?
    // The work one login does, however it ends (the PBKDF2 rounds computed so far - for the test of review 5 SEC3)
    static unsigned long long hash_rounds_done();
    int  card_max_level() const { return card_max_level_; }
    // System > Users > Register card: the next card read (within 30 s) becomes this user's.
    void await_card(const std::string& name);
    std::string awaiting_card();                              // the user waiting for a card ("" none, or the time ran out)
    std::string take_card(const std::string& code);           // the card read for the user waiting: a message
    std::string set_card(const std::string& name, const std::string& code);   // "" code: no card; "" = done, else a message
    int  failures_left(const std::string& name) const;        // tries before the lock
    int  locked_for(const std::string& name) const;           // seconds until this user may try again (0: not locked)

    // Something needs `required`: show the login screen; after a login that is high enough
    // continue to resume_screen ("" = back to where the operator was).
    void request_login(int required, const std::string& resume_screen = "", const std::string& anim = "fade");
    // The login screen is done (ok = a user logged in): go on to the pending screen or back.
    void finish_login(bool ok);
    int  required() const { return required_; }               // what the pending request needs (0 = none)

    // Auto logout; call regularly on the UI thread.
    void poll();
    void set_home(const std::string& screen) { home_ = screen; }   // where to go when a logout closes a screen

    // ---- editing on the device (stored in project.local.json). Return "" or a message.
    std::string set_user(const std::string& name, int level, const std::string& pin);   // add, or change (pin "" = keep)
    std::string remove_user(const std::string& name);
    // What set_user would refuse, without changing anything ("" = it would be taken): for a page that asks a question
    // before it saves
    std::string user_problem(const std::string& name, int level, const std::string& pin) const;

    static std::string hash_pin(const std::string& salt, const std::string& pin);    // the form up to 0.8: sha256 of "<salt>:<pin>"
    static bool valid_pin(const std::string& pin);            // 4..8 digits
    // A PIN that is tried first by whoever guesses: why ("" = it is not one of those). Fewer than 4 digits, the same
    // digit throughout ("0000"), digits in a row up or down ("1234", "9876", "7890"). `--check` names such a
    // "pin" of project.json as advice and the designer lists it, unless its user says "pin_temporary": true (review 5, MD5).
    static std::string weak_pin(const std::string& pin);
    static bool valid_name(const std::string& name);          // 1..16 of letters, digits, _ - . space

    // hml_runtime --check / --render: every screen can be shown (the highest level, no PIN asked).
    // Nothing is operated in that mode.
    void preview_as_highest() { if(enabled()) set_current("preview", max_level()); }
    // hml_runtime --test ("login") and --render --user: this user of the project without the PIN, "" = nobody. No try is
    // counted and nothing is recorded. false: no such user. Never on a device: a login there is login() or a card.
    bool preview_as(const std::string& name);
    // Tests: replace the clocks (milliseconds; inactive = since the last input).
    void set_clock(std::function<uint32_t()> now_ms, std::function<uint32_t()> inactive_ms);

private:
    struct Lock { std::string name; int failures = 0; uint32_t until_ms = 0; bool locked = false; int locks = 0; };   // locks: in a row, without a good PIN
    void load_locks();                                        // from the device's data folder
    void save_locks() const;
    UserInfo* card_user(const std::string& code);             // whose card it is (nullptr: nobody's)
    void set_current(const std::string& name, int level);
    int         card_max_level_ = 0;
    int         card_spent_ = 0;                              // of kCardFree: codes that were no card
    uint32_t    card_spent_ms_ = 0;                           // when the last one was given back
    bool        card_slow_said_ = false;
    mutable bool locks_unwritten_said_ = false;               // save_locks: said once for a project
    void        card_refill();
    void        burn_like_a_login(const std::string& pin) const;   // the hash of a PIN nobody has
    std::string card_for_;                                    // await_card
    uint32_t    card_until_ = 0;
    std::string save_local();
    Lock& lock_of(const std::string& name);
    uint32_t now() const;
    uint32_t inactive() const;

    bool enabled_ = false, local_ = false;
    std::vector<std::string> level_names_;
    std::vector<UserInfo> list_;
    std::string store_, home_;
    int auto_logout_s_ = 0, max_failures_ = 5, lock_s_ = 60, system_level_ = 0;
    std::string name_;
    int level_ = 0;
    uint32_t login_at_ms_ = 0;
    std::vector<Lock> locks_;
    int required_ = 0;
    std::string resume_, resume_anim_;
    std::function<uint32_t()> now_fn_, inactive_fn_;
};

Users& users();

// The built-in login screen ("__login") and its actions (system_users.cpp).
std::vector<json> login_screens(int width, int height);
void register_user_actions();
void reset_login_screen();           // nobody picked, nothing typed (Users::clear)
bool login_screen_touched();         // a user is picked or something is typed (tests: what a test leaves behind)
void login_tick();                   // the countdown of a lock on the login screen (Users::poll)
void refresh_login_tags();          // after the user list or the login state changed
void login_screen_say(const std::string& english);   // the message line of the login screen (until a key; system_users.cpp)

} // namespace hml
