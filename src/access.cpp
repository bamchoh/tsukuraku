#include "access.hpp"
#include "users.hpp"       // Users::valid_name / valid_pin
#include "util.hpp"

#include <algorithm>

namespace hml {

namespace {

void warn(std::vector<std::string>* warnings, const std::string& text)
{
    if(warnings) warnings->push_back(text);
}

void parse_list(const json* arr, int max_level, std::vector<UserInfo>& out, std::vector<std::string>* warnings)
{
    if(!arr || !arr->is_array()) return;
    for(const json& j : *arr) {
        if(!j.is_object()) continue;
        UserInfo u;
        u.name = jstr(j, "name", "");
        if(!Users::valid_name(u.name)) { warn(warnings, vformat("users: invalid user name '%s' (1..16 of letters, digits, _ - . space), skipped", u.name.c_str())); continue; }
        if(std::any_of(out.begin(), out.end(), [&](const UserInfo& o) { return iequals(o.name, u.name); })) {
            warn(warnings, vformat("users: user '%s' is defined twice, the second one is skipped", u.name.c_str()));
            continue;
        }
        u.level = static_cast<int>(jnum(j, "level", 1));
        if(u.level < 1 || u.level > max_level) {
            warn(warnings, vformat("users: user '%s': level %d is outside 1..%d", u.name.c_str(), u.level, max_level));
            u.level = std::clamp(u.level, 1, max_level);
        }
        u.pin = UserSecret::parse(jstr(j, "pin_hash", ""));
        if(u.pin.empty()) {
            // "pin" may be written as a number in a hand-made file
            // (kept as written - the file has it in the clear anyway; hashed when the list is written on the device)
            const json* p = jget(j, "pin");
            std::string pin = p && p->is_string() ? p->get<std::string>() : p && p->is_number_integer() ? std::to_string(p->get<long long>()) : "";
            if(!Users::valid_pin(pin)) { warn(warnings, vformat("users: user '%s' has no usable PIN (4..8 digits), skipped", u.name.c_str())); continue; }
            u.pin = UserSecret::plain(pin);
        }
        // the card: written plainly in the project ("card"), or as kept on the device ("card_hash")
        u.card = UserSecret::parse(jstr(j, "card_hash", ""));
        if(u.card.empty())
            if(const std::string card = jstr(j, "card", ""); !card.empty()) u.card = UserSecret::plain("card:" + card);
        if(out.size() >= UsersConfig::kMaxUsers) {
            warn(warnings, vformat("users: more than %d users, '%s' and the rest are skipped", static_cast<int>(UsersConfig::kMaxUsers), u.name.c_str()));
            break;
        }
        out.push_back(std::move(u));
    }
}

std::string seconds(int s) { return s <= 0 ? std::string("never") : std::to_string(s) + " s"; }

const UserInfo* find_user(const UsersConfig& c, const std::string& name)
{
    for(const UserInfo& u : c.list) if(iequals(u.name, name)) return &u;
    return nullptr;
}

} // namespace

UsersConfig users_config(const json* section, const json* local, std::vector<std::string>* warnings)
{
    UsersConfig c;
    c.enabled = section && section->is_object() && jbool(*section, "enabled", true);
    if(!c.enabled) return c;
    if(const json* names = jget(*section, "levels"); names && names->is_array())
        for(const json& n : *names) if(n.is_string() && c.level_names.size() < UsersConfig::kMaxLevels) c.level_names.push_back(n.get<std::string>());
    if(c.level_names.empty()) c.level_names = { "Operator", "Maintenance", "Admin" };
    const json* local_list = local && local->is_object() ? jget(*local, "list") : nullptr;
    c.local = local_list && local_list->is_array();
    parse_list(c.local ? local_list : jget(*section, "list"), c.max_level(), c.list, warnings);
    c.auto_logout_s = std::max(0, static_cast<int>(jnum(*section, "auto_logout_s", 300)));
    c.max_failures = std::max(1, static_cast<int>(jnum(*section, "max_failures", 5)));
    c.lock_s = std::max(1, static_cast<int>(jnum(*section, "lock_s", 60)));
    c.system_level = std::clamp(static_cast<int>(jnum(*section, "system_level", c.max_level())), 0, c.max_level());
    // a card alone opens no more than one level below the system settings (they ask for the PIN)
    c.card_max_level = std::clamp(static_cast<int>(jnum(*section, "card_max_level", c.system_level > 1 ? c.system_level - 1 : c.max_level())), 0, c.max_level());
    if(c.list.empty()) warn(warnings, "users: no user is defined: nobody can log in");
    else if(c.system_level > 0 && std::none_of(c.list.begin(), c.list.end(), [&](const UserInfo& u) { return u.level >= c.system_level; }))
        warn(warnings, vformat("users: no user has level %d: nobody can open the system settings", c.system_level));
    return c;
}

std::string hold_written(const json& sa)
{
    const json* h = jget(sa, "hold");
    if(!h) return "top_left";
    return h->is_string() ? h->get<std::string>() : std::string();
}

SystemAccessHold system_access_hold(const json* section)
{
    SystemAccessHold h;
    if(!section) return h;
    if(!section->is_object()) {
        // (#452 Q2-4: "system_access": "none" / false / null / [] opened the top left corner without a word)
        h.corner = "none";
        h.problem = SystemAccessHold::Problem::NotAnObject;
        h.written = json_text(*section);
        return h;
    }
    const std::string where = hold_written(*section);
    h.corner = "none";
    bool known = false;
    for(const char* k : { "top_left", "top_right", "bottom_left", "bottom_right", "none" })
        if(iequals(where, k)) { h.corner = k; known = true; }
    if(!known) {
        h.problem = SystemAccessHold::Problem::UnknownCorner;
        h.written = where.empty() ? json_text(*jget(*section, "hold")) : where;
    }
    const json* hs = jget(*section, "hold_s");
    const double s = jnum(*section, "hold_s", 3);
    h.hold_s_bad = hs && (!hs->is_number() || s < 2 || s > 10);
    h.hold_s = std::clamp(s, 2.0, 10.0);
    return h;
}

std::string SystemAccessHold::problem_text() const
{
    switch(problem) {
        case Problem::NotAnObject:
            return "\"system_access\" is " + written + ", not { \"hold\": \"top_left\", \"hold_s\": 3 }: it is taken as \"hold\": \"none\" - no corner opens the system settings";
        case Problem::UnknownCorner:
            return "system_access.hold must be top_left, top_right, bottom_left, bottom_right or none (got '" + written + "'): no corner opens the system settings";
        default: return "";
    }
}

ProjectAccess ProjectAccess::of(const json& root, const json* local_users)
{
    ProjectAccess a;
    if(!root.is_object()) return a;
    a.users = users_config(jget(root, "users"), local_users);
    // (as SystemAccess::configure reads it - the same reader)
    const SystemAccessHold h = system_access_hold(jget(root, "system_access"));
    a.hold = h.corner;
    a.hold_s = h.hold_s;
    return a;
}

std::vector<std::string> ProjectAccess::lines() const
{
    std::vector<std::string> out;
    if(!users.enabled) out.push_back("No users: everybody may operate everything and open the system settings");
    else {
        for(const UserInfo& u : users.list) out.push_back("User " + u.name + ": level " + std::to_string(u.level) + (u.has_card() ? ", PIN and card" : ", PIN"));
        if(users.list.empty()) out.push_back("No user is defined: nobody can log in");
        out.push_back(users.system_level > 0 ? "System settings: from level " + std::to_string(users.system_level) : std::string("System settings: for everybody, without a login"));
        out.push_back("A card alone logs in up to level " + std::to_string(users.card_max_level));
        out.push_back("Automatic logout: " + seconds(users.auto_logout_s));
        out.push_back("Locked for " + std::to_string(users.lock_s) + " s after " + std::to_string(users.max_failures) + " wrong PINs");
    }
    out.push_back(hold == "none" ? std::string("No corner opens the system settings") : "The " + hold + " corner, held " + vformat("%g", hold_s) + " s, opens the system settings");
    return out;
}

std::vector<AccessChange> access_changes(const ProjectAccess& now, const ProjectAccess& next)
{
    std::vector<AccessChange> out;
    auto add = [&out](const std::string& text, bool wider) { out.push_back(AccessChange{ text, wider }); };
    const UsersConfig& a = now.users;
    const UsersConfig& b = next.users;
    if(a.enabled && !b.enabled) add("User management is switched off: everybody may operate everything and open the system settings", true);
    else if(!a.enabled && b.enabled) add("User management is switched on (" + std::to_string(b.list.size()) + " user(s)): a login is asked for", false);
    else if(a.enabled && b.enabled) {
        for(const UserInfo& u : b.list) {
            const UserInfo* was = find_user(a, u.name);
            if(!was) { add("Adds the user " + u.name + " (level " + std::to_string(u.level) + (u.has_card() ? ", with a card)" : ")"), true); continue; }
            if(was->level != u.level) add("User " + u.name + ": level " + std::to_string(was->level) + " -> " + std::to_string(u.level), u.level > was->level);
            if(!was->pin.same_as(u.pin)) add("User " + u.name + ": another PIN", true);
            if(!was->has_card() && u.has_card()) add("User " + u.name + ": a card is added", true);
            else if(was->has_card() && !u.has_card()) add("User " + u.name + ": the card is removed", false);
            else if(!was->card.same_as(u.card)) add("User " + u.name + ": another card", true);
        }
        for(const UserInfo& u : a.list) if(!find_user(b, u.name)) add("Removes the user " + u.name, false);
        if(a.system_level != b.system_level)
            add("System settings: from level " + std::to_string(a.system_level) + " -> " + std::to_string(b.system_level), b.system_level < a.system_level);
        if(a.card_max_level != b.card_max_level)
            add("A card alone logs in up to level " + std::to_string(a.card_max_level) + " -> " + std::to_string(b.card_max_level), b.card_max_level > a.card_max_level);
        if(a.auto_logout_s != b.auto_logout_s)
            add("Automatic logout: " + seconds(a.auto_logout_s) + " -> " + seconds(b.auto_logout_s), a.auto_logout_s != 0 && (b.auto_logout_s == 0 || b.auto_logout_s > a.auto_logout_s));
        if(a.max_failures != b.max_failures)
            add("Wrong PINs before a lock: " + std::to_string(a.max_failures) + " -> " + std::to_string(b.max_failures), b.max_failures > a.max_failures);
        if(a.lock_s != b.lock_s) add("Lock after wrong PINs: " + std::to_string(a.lock_s) + " s -> " + std::to_string(b.lock_s) + " s", b.lock_s < a.lock_s);
        if(a.max_level() != b.max_level()) add("Levels: " + std::to_string(a.max_level()) + " -> " + std::to_string(b.max_level()), false);
    }
    if(now.hold != next.hold) add("Corner that opens the system settings: " + now.hold + " -> " + next.hold, now.hold == "none");
    if(now.hold_s != next.hold_s) add("Hold time of that corner: " + vformat("%g", now.hold_s) + " s -> " + vformat("%g", next.hold_s) + " s", false);
    return out;
}

std::string access_changes_text(const std::vector<AccessChange>& changes, bool only_wider)
{
    std::string out;
    for(const AccessChange& c : changes) {
        if(only_wider && !c.wider) continue;
        out += (out.empty() ? "" : "\n") + c.text;
    }
    return out;
}

bool access_widens(const std::vector<AccessChange>& changes)
{
    return std::any_of(changes.begin(), changes.end(), [](const AccessChange& c) { return c.wider; });
}

const std::vector<AccessKeyInfo>& access_keys()
{
    static const std::vector<AccessKeyInfo> keys{
        { "users", "enabled", true, "false: nothing is restricted any more" },
        { "users", "levels", true, "how many levels there are decides what system_level and card_max_level are when they are not written, and the highest level a user can have; the names are only shown" },
        { "users", "list", true, "who the users are" },
        { "users", "system_level", true, "lower: more users open the system settings" },
        { "users", "card_max_level", true, "higher: a card alone, without the PIN, logs a higher level in" },
        { "users", "auto_logout_s", true, "longer or 0: a login that was left stays open" },
        { "users", "max_failures", true, "more: more PINs can be tried before the lock" },
        { "users", "lock_s", true, "shorter: PINs can be tried faster" },
        { "users.list", "name", true, "a new name is a new user" },
        { "users.list", "level", true, "higher: the user may do more" },
        { "users.list", "pin", true, "another PIN: whoever knows it is that user" },
        { "users.list", "pin_hash", true, "another PIN: whoever knows it is that user" },
        { "users.list", "card", true, "a card added or changed: whoever holds it is that user" },
        { "users.list", "card_hash", true, "a card added or changed: whoever holds it is that user" },
        { "users.list", "pin_temporary", false, "a note for --check and the designer: this PIN is a first one, to be changed on the device - it gives nobody anything" },
        { "system_access", "hold", true, "a corner where there was none: a way to the system settings that was closed" },
        { "system_access", "hold_s", true, "(said, never asked about: how long the corner is held)" },
    };
    return keys;
}

std::vector<std::string> access_keys_of(const std::string& section)
{
    std::vector<std::string> out;
    for(const AccessKeyInfo& k : access_keys()) if(section == k.section) out.push_back(k.key);
    return out;
}

const std::vector<SectionInfo>& project_sections()
{
    using K = SectionKind;
    static const std::vector<SectionInfo> sections{
        // ---- what reaches outward or runs by itself: in the fingerprint (capabilities.cpp)
        { "drivers", K::Fingerprint, "every driver that is started, with all its settings" },
        { "tags", K::Fingerprint, "the limits (min, max) of the tags a driver speaks of; the rest of a tag is a name and a type" },
        { "scripts", K::Fingerprint, "the code, and the files it comes from" },
        { "screens", K::Fingerprint, "the scripts their actions carry; what a button writes is done by the person who presses it" },
        { "schedules", K::Fingerprint, "when, and all they do" },
        { "transfers", K::Fingerprint, "values copied from tag to tag" },
        { "simulation", K::Fingerprint, "values that change by themselves (they reach a device when a driver has the tag)" },
        { "scanner", K::Fingerprint, "what a scan does" },
        { "mail", K::Fingerprint, "where mail goes, and what it carries" },
        { "uploads", K::Fingerprint, "where the logs are sent" },
        { "remote", K::Fingerprint, "the port for viewers (the password is the device's own)" },
        // ---- who may do what on the device: compared with the project that runs (access_changes)
        { "users", K::Access, "see access_keys()" },
        { "system_access", K::Access, "see access_keys()" },
        // ---- the device itself: drawn, recorded, sounded there
        { "title", K::Local, "a name" },
        { "start_screen", K::Local, "which screen is shown first" },
        { "font", K::Local, "a file of the project" },
        { "theme", K::Local, "colours" },
        { "display", K::Local, "size and the devices of this panel" },
        { "locale", K::Local, "how dates and numbers are written" },
        { "alarms", K::Local, "shown and recorded on the device; what is mailed is in \"mail\"; ack_level and shelve_level are levels the project asks for, like a button's" },
        { "data_log", K::Local, "recorded on the device, inside the project folder; sent only by \"uploads\"" },
        { "operation_log", K::Local, "recorded on the device; installs, logins and refusals also go to the device's own security.log, which no project can switch off" },
        { "system_log", K::Local, "recorded on the device" },
        { "recipes", K::Local, "written when an operator loads one" },
        { "screen_saver", K::Local, "the screen of this panel" },
        { "sound", K::Local, "the speaker of this panel" },
        { "texts", K::Local, "what is shown" },
        { "languages", K::Local, "what is shown" },
        { "language", K::Local, "what is shown" },
        { "system_language", K::Local, "what is shown" },
        { "key_management", K::Local, "the page System > Keys: behind the system level, and every key is accepted by a person at the device; the file is one inside the project folder" },
        { "comm_warning", K::Local, "a badge on the screen" },
        { "comm_warning_reopen_min", K::Local, "a badge on the screen" },
        { "usability", K::Local, "advice only: the limits of --check --usability and the designer's usability check" },
        { "equipment", K::Local, "names only: which tags and screens belong to which machine (--check and the designer read it, the runtime does not)" },
    };
    return sections;
}

} // namespace hml
