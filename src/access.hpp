// Who may do what on the device - as a project (and the device's own project.local.json) sets it.
//
// A project draws screens and says which level a button asks for: that is its own business. But who the users are,
// with which PIN and card, from which level the system settings open (System > Deploy, Users, Keys, Remote ...) and
// how hard it is to get past the login decide who administers the DEVICE. A project that arrives from a designer must
// not change that without a person at the device: a new user with a known PIN and "system_level": 1 is all it takes
// to own it (review 5 SEC1). So:
//
//   users_config()   reads "users" exactly as the runtime uses it (Users::load calls it: there is one reader)
//   ProjectAccess    that, with the corner that opens the system settings ("system_access")
//   access_changes() what an install changes, in words, each marked "wider" or not. Wider - a user added, a level
//                    raised, another PIN or card, the system settings from a lower level, a login that is easier to
//                    get past, user management switched off - is the operator's to agree to at the device. A change
//                    that only takes away (a user removed, a higher level asked, a shorter auto logout) gives nobody
//                    anything they did not have: it is installed and written to the log, not asked about.
//   access_keys()    every key of project.json that is looked at here. --check takes its list of known keys from this
//                    table, and a test walks it: a key that is added to "users" is either compared or said not to
//                    matter - it cannot be forgotten.
//   project_sections() the same for the sections of project.json and what the capability fingerprint covers.
//
// No dependency on LVGL.
#pragma once
#include <string>
#include <vector>
#include "jsonutil.hpp"

namespace hml {

// A PIN or a card number as it is kept.
struct UserSecret {
    enum class Kind { None, Plain, Sha256, Pbkdf2 };
    Kind        kind = Kind::None;
    std::string salt, hash;        // Plain: hash is the text itself, as the project file has it ("pin": "1111")
    int         rounds = 0;        // Pbkdf2
    static constexpr int kRounds = 20000;                        // what is written now (see users.cpp)
    static constexpr int kMinRounds = 1000, kMaxRounds = 2000000;   // what is read (a file cannot ask for minutes)
    bool empty() const { return kind == Kind::None; }
    bool matches(const std::string& text) const;
    bool current() const { return kind == Kind::Pbkdf2 && rounds >= kRounds; }   // nothing to write anew
    std::string stored() const;                                  // for "pin_hash" / "card_hash" (not for Plain)
    static UserSecret parse(const std::string& stored);          // None when it is neither form
    static UserSecret plain(const std::string& text);
    static UserSecret make(const std::string& text, const std::string& salt = "");   // PBKDF2 ("" = a new salt)
    // The same secret? Two hashes: the same text of "pin_hash". One written plainly: does the other take it?
    bool same_as(const UserSecret& other) const;
};

struct UserInfo {
    std::string name;
    int         level = 1;
    UserSecret  pin;
    UserSecret  card;              // of "card:<number>" (None: no card)
    bool has_card() const { return !card.empty(); }
};

// "users" as the runtime uses it.
struct UsersConfig {
    static constexpr size_t kMaxUsers = 16, kMaxLevels = 9;
    bool enabled = false;
    bool local = false;                       // the list is the device's own (project.local.json)
    std::vector<std::string> level_names;     // of level 1, 2 ... ("@ID" of texts not resolved)
    std::vector<UserInfo> list;
    int auto_logout_s = 0, max_failures = 5, lock_s = 60, system_level = 0, card_max_level = 0;
    int max_level() const { return static_cast<int>(level_names.size()); }
};
// section = "users" of project.json (nullptr = none); local = "users" of project.local.json (nullptr = none).
// warnings: what was skipped or put right, for the log.
UsersConfig users_config(const json* section, const json* local, std::vector<std::string>* warnings = nullptr);

struct ProjectAccess {
    UsersConfig users;
    std::string hold = "top_left";            // the corner that opens the system settings ("none": no corner)
    double      hold_s = 3;
    // root: project.json. local_users: "users" of the device's project.local.json (nullptr = none).
    static ProjectAccess of(const json& root, const json* local_users = nullptr);
    // For a person, one line each; no PIN, no card number, no hash.
    std::vector<std::string> lines() const;
};

// system_access.hold as it is written: "top_left" when the key is missing; the text as it is when it is a text; and
// "" when it is something else (false, 0, null, a list) - not a corner: none. (A non-text fell back to "top_left" without
// a word: "hold": false opened the corner it was meant to close - #452 P10.)
std::string hold_written(const json& system_access);

// The corner that opens the system settings, as the device reads "system_access" - ONE reader for the device
// (SystemAccess::configure), ProjectAccess (the deploy's question, --check's advice) and --check's problems:
//   no "system_access"                 the top left corner, 3 s
//   present, not an object             ("none", false, null, [] ...) no corner - it opened the top left one without a word
//   an object                          "hold" (hold_written; any case of the letters; one it does not know: none),
//                                      "hold_s" 2 .. 10 (the nearest)
struct SystemAccessHold {
    enum class Problem { None, NotAnObject, UnknownCorner };
    std::string corner = "top_left";          // top_left, top_right, bottom_left, bottom_right or none
    double      hold_s = 3;
    Problem     problem = Problem::None;
    std::string written;                      // (UnknownCorner) the hold as written; (NotAnObject) the section as JSON
    bool        hold_s_bad = false;           // hold_s was written and is not 2 .. 10 (or not a number)
    // The problem in English, for the log and --check ("" when none)
    std::string problem_text() const;
};
SystemAccessHold system_access_hold(const json* section);

struct AccessChange {
    std::string text;              // "adds the user pwn (level 3)", "System settings: from level 3 -> 1"
    bool        wider = false;     // somebody can do more than before: asked about at the device
};
std::vector<AccessChange> access_changes(const ProjectAccess& now, const ProjectAccess& next);
// The changes as lines ("! " before one that widens), and whether any widens.
std::string access_changes_text(const std::vector<AccessChange>& changes, bool only_wider = false);
bool access_widens(const std::vector<AccessChange>& changes);

// ---- the tables the tests walk
struct AccessKeyInfo {
    const char* section;           // "users", "users.list", "system_access"
    const char* key;
    bool        compared;          // looked at by access_changes()
    const char* note;              // compared: what widens. Not compared: why it gives nobody anything.
};
const std::vector<AccessKeyInfo>& access_keys();
std::vector<std::string> access_keys_of(const std::string& section);     // the names, for --check

enum class SectionKind {
    Fingerprint,                   // part of what the capability fingerprint hashes: a change is asked about
    Access,                        // compared by access_changes()
    Local,                         // draws, records or sounds on the device itself: nothing leaves it, nobody gains a right
};
struct SectionInfo { const char* name; SectionKind kind; const char* note; };
const std::vector<SectionInfo>& project_sections();                      // every top-level key of project.json

} // namespace hml
