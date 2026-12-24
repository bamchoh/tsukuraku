#include "users.hpp"
#include "texts.hpp"
#include "key_service.hpp"      // sha256_hex
#include "operation_log.hpp"
#include "tag.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "device_state.hpp"
#include "lvgl.h"
#include "mbedtls/md.h"
#include "mbedtls/pkcs5.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <ctime>
#include <map>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace hml {

namespace {

constexpr size_t kMaxUsers = UsersConfig::kMaxUsers;
const char* kLoginScreen = "__login";

void set_tag(const std::string& name, TagType type, const Value& v)
{
    Tag* t = tags().find(name);
    if(!t) tags().create(name, type, &v, false, 0, 0);
    else t->set(v, nullptr);
}

std::string new_salt()
{
    static std::mt19937_64 rng{ std::random_device{}() ^ static_cast<uint64_t>(millis()) };
    return vformat("%016llx", static_cast<unsigned long long>(rng()));
}

bool same_name(const std::string& a, const std::string& b) { return iequals(a, b); }

const char* kPbkdf2 = "pbkdf2-sha256";
const char* kLockFile = "login_locks.json";

std::atomic<unsigned long long> s_rounds{ 0 };

std::string pbkdf2_hex(const std::string& text, const std::string& salt, int rounds)
{
    s_rounds += static_cast<unsigned long long>(std::max(rounds, 0));
    unsigned char out[32] = {};
    if(mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, reinterpret_cast<const unsigned char*>(text.data()), text.size(),
                                     reinterpret_cast<const unsigned char*>(salt.data()), salt.size(), static_cast<unsigned int>(rounds), sizeof out, out) != 0) return "";
    static const char* hex = "0123456789abcdef";
    std::string s;
    for(unsigned char b : out) { s += hex[b >> 4]; s += hex[b & 15]; }
    return s;
}

// (no early end at the first character that differs)
bool same_secret(const std::string& a, const std::string& b)
{
    if(a.size() != b.size()) return false;
    unsigned char d = 0;
    for(size_t i = 0; i < a.size(); i++) d = static_cast<unsigned char>(d | (a[i] ^ b[i]));
    return d == 0;
}

bool is_hex64(const std::string& s)
{
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}

} // namespace

// ================================================================ how a PIN or a card number is kept
//
// kRounds: PBKDF2-HMAC-SHA256 as mbedTLS computes it takes about 1 us a round on a desktop PC (measured: 60 000
// rounds in 63 ms), and a Raspberry Pi 4 - SHA-256 in software on a core four to five times slower - about 4 to 5 us.
// 20 000 rounds: about 20 ms on the PC, 80 to 100 ms on the Pi - once for a login, not felt at the keypad (and once
// for a scan when a user has a card) - and 20 000 times the work of the single SHA-256 before for whoever tries PINs.

bool UserSecret::matches(const std::string& text) const
{
    switch(kind) {
    case Kind::Plain:  return same_secret(hash, text);
    case Kind::Sha256: return same_secret(sha256_hex(salt + ":" + text), hash);
    case Kind::Pbkdf2: { const std::string h = pbkdf2_hex(text, salt, rounds); return !h.empty() && same_secret(h, hash); }
    default:           return false;
    }
}

std::string UserSecret::stored() const
{
    if(kind == Kind::Sha256) return salt + "$" + hash;
    if(kind == Kind::Pbkdf2) return std::string(kPbkdf2) + "$" + std::to_string(rounds) + "$" + salt + "$" + hash;
    return "";
}

UserSecret UserSecret::parse(const std::string& stored)
{
    UserSecret s;
    std::vector<std::string> parts;
    size_t from = 0;
    for(size_t at; (at = stored.find('$', from)) != std::string::npos; from = at + 1) parts.push_back(stored.substr(from, at - from));
    parts.push_back(stored.substr(from));
    if(parts.size() == 2 && is_hex64(parts[1])) { s.kind = Kind::Sha256; s.salt = parts[0]; s.hash = parts[1]; }
    else if(parts.size() == 4 && parts[0] == kPbkdf2 && is_hex64(parts[3]) && parts[1].size() <= 7 && !parts[1].empty() &&
            std::all_of(parts[1].begin(), parts[1].end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
        const int rounds = std::atoi(parts[1].c_str());
        if(rounds >= kMinRounds && rounds <= kMaxRounds) { s.kind = Kind::Pbkdf2; s.rounds = rounds; s.salt = parts[2]; s.hash = parts[3]; }
    }
    if(s.kind != Kind::None) for(char& c : s.hash) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

UserSecret UserSecret::plain(const std::string& text)
{
    UserSecret s;
    s.kind = Kind::Plain;
    s.hash = text;
    return s;
}

UserSecret UserSecret::make(const std::string& text, const std::string& salt)
{
    UserSecret s;
    s.kind = Kind::Pbkdf2;
    s.rounds = kRounds;
    s.salt = salt.empty() ? new_salt() : salt;
    s.hash = pbkdf2_hex(text, s.salt, s.rounds);
    return s;
}

bool UserSecret::same_as(const UserSecret& other) const
{
    if(empty() || other.empty()) return empty() == other.empty();
    if(kind == Kind::Plain && other.kind == Kind::Plain) return same_secret(hash, other.hash);
    if(kind == Kind::Plain) return other.matches(hash);
    if(other.kind == Kind::Plain) return matches(other.hash);
    return stored() == other.stored();
}

// ================================================================ static helpers

std::string Users::hash_pin(const std::string& salt, const std::string& pin) { return sha256_hex(salt + ":" + pin); }

std::string Users::weak_pin(const std::string& pin)
{
    if(pin.size() < 4) return "fewer than 4 digits";
    if(std::all_of(pin.begin(), pin.end(), [&](char c) { return c == pin[0]; })) return "the same digit throughout";
    bool up = true, down = true;
    for(size_t i = 1; i < pin.size(); i++) {
        if(!std::isdigit(static_cast<unsigned char>(pin[i - 1])) || !std::isdigit(static_cast<unsigned char>(pin[i]))) return "";
        const int step = (pin[i] - pin[i - 1] + 10) % 10;        // ("7890": the digits of the pad, round)
        up = up && step == 1;
        down = down && step == 9;
    }
    return up || down ? "digits in a row" : "";
}

bool Users::valid_pin(const std::string& pin)
{
    if(pin.size() < 4 || pin.size() > 8) return false;
    return std::all_of(pin.begin(), pin.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

bool Users::valid_name(const std::string& name)
{
    if(name.empty() || name.size() > 16 || name.front() == ' ' || name.back() == ' ') return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == ' '; });
}

// ================================================================ loading

void Users::load(const json* section, const json* local, const std::string& store)
{
    clear();
    store_ = store;
    // (read by the function that says what an install changes - access.hpp: what is compared is what is used)
    std::vector<std::string> warnings;
    UsersConfig c = users_config(section, local, &warnings);
    for(const std::string& w : warnings) HML_WARN("%s", w.c_str());
    enabled_ = c.enabled;
    if(enabled_) {
        level_names_ = std::move(c.level_names);
        local_ = c.local;
        list_ = std::move(c.list);
        auto_logout_s_ = c.auto_logout_s;
        max_failures_ = c.max_failures;
        lock_s_ = c.lock_s;
        system_level_ = c.system_level;
        card_max_level_ = c.card_max_level;
        HML_INFO("users: %d user(s)%s, %d level(s), auto logout %d s", static_cast<int>(list_.size()), local_ ? " from project.local.json" : "",
                 max_level(), auto_logout_s_);
        load_locks();
    }
    update_tags();
}

void Users::clear()
{
    enabled_ = local_ = false;
    level_names_.clear();
    list_.clear();
    locks_.clear();
    name_.clear();
    level_ = 0;
    required_ = 0;
    resume_.clear();
    auto_logout_s_ = 0;
    system_level_ = 0;
    card_max_level_ = 0;
    card_spent_ = 0;
    card_slow_said_ = false;
    locks_unwritten_said_ = false;
    card_for_.clear();
    home_.clear();
    resume_anim_.clear();
    reset_login_screen();                      // (the user picked and the digits typed are of the users that are gone)
}

std::string Users::level_name(int level) const
{
    return level >= 1 && level <= max_level() ? texts().resolve(level_names_[static_cast<size_t>(level - 1)]) : std::string();
}

std::vector<std::string> Users::level_names() const
{
    std::vector<std::string> out;
    for(int l = 1; l <= max_level(); l++) out.push_back(level_name(l));
    return out;
}

void Users::update_tags()
{
    set_tag("sys.user.name", TagType::String, Value::string(name_));
    set_tag("sys.user.level", TagType::Int, Value::number(level_, TagType::Int));
    set_tag("sys.user.level_name", TagType::String, Value::string(level_name(level_)));
    set_tag("sys.user.logged_in", TagType::Bool, Value::number(level_ > 0 ? 1 : 0, TagType::Bool));
}

// ================================================================ login / logout

void Users::set_clock(std::function<uint32_t()> now_ms, std::function<uint32_t()> inactive_ms)
{
    now_fn_ = std::move(now_ms);
    inactive_fn_ = std::move(inactive_ms);
}

uint32_t Users::now() const { return now_fn_ ? now_fn_() : millis(); }
uint32_t Users::inactive() const { return inactive_fn_ ? inactive_fn_() : lv_display_get_inactive_time(nullptr); }

Users::Lock& Users::lock_of(const std::string& name)
{
    for(Lock& l : locks_) if(same_name(l.name, name)) return l;
    locks_.push_back(Lock{ name, 0, 0, false });
    return locks_.back();
}

// ---- wrong PINs and locks over a restart: <the device's data folder>/login_locks.json
//   { "projects": { "<project.local.json of the project>": { "at": <s>, "users": { "<name>": { "failures", "locks", "until" } } } } }
// until: the time of day (s since 1970) the lock ends. A clock that was set back does not make a lock longer than it
// was meant to be: what is left is never more than the longest lock (an hour).
void Users::load_locks()
{
    if(device_state_dir().empty() || store_.empty()) return;
    const json state = device_state_read(kLockFile);
    const json* mine = jget(jget(jget(state, "projects"), device_file_key(store_).c_str()), "users");
    if(!mine || !mine->is_object()) return;
    const int64_t wall = static_cast<int64_t>(std::time(nullptr));
    for(auto it = mine->begin(); it != mine->end(); ++it) {
        if(!it.value().is_object()) continue;
        const auto u = std::find_if(list_.begin(), list_.end(), [&](const UserInfo& x) { return same_name(x.name, it.key()); });
        if(u == list_.end()) continue;
        Lock l;
        l.name = u->name;
        l.failures = std::clamp(static_cast<int>(jnum(it.value(), "failures", 0)), 0, 1000000);
        l.locks = std::clamp(static_cast<int>(jnum(it.value(), "locks", 0)), 0, 1000);
        const int64_t left = std::min<int64_t>(static_cast<int64_t>(jnum(it.value(), "until", 0)) - wall, 3600);
        if(left > 0) { l.locked = true; l.until_ms = now() + static_cast<uint32_t>(left) * 1000u; }
        else if(l.failures >= max_failures_) l.failures = 0;       // the lock ran out while the device was off: a fresh set of tries
        locks_.push_back(l);
    }
}

void Users::save_locks() const
{
    if(device_state_dir().empty() || store_.empty()) return;
    json state = device_state_read(kLockFile);
    if(!state.contains("projects") || !state["projects"].is_object()) state["projects"] = json::object();
    json& projects = state["projects"];
    const std::string key = device_file_key(store_);
    const int64_t wall = static_cast<int64_t>(std::time(nullptr));
    json mine = json::object();
    for(const Lock& l : locks_) {
        const int32_t left = l.locked ? static_cast<int32_t>(l.until_ms - now()) : 0;
        if(l.failures == 0 && l.locks == 0 && left <= 0) continue;
        mine[l.name] = { { "failures", l.failures }, { "locks", l.locks }, { "until", left > 0 ? wall + (left + 999) / 1000 : 0 } };
    }
    if(mine.empty()) {
        if(!projects.contains(key)) return;                        // (nothing was kept, nothing is: no write for every login)
        projects.erase(key);
    }
    else projects[key] = { { "at", wall }, { "users", mine } };
    while(projects.size() > 16) {                                  // (projects that were on this device once)
        auto oldest = projects.begin();
        for(auto it = projects.begin(); it != projects.end(); ++it) if(jnum(it.value(), "at", 0) < jnum(oldest.value(), "at", 0)) oldest = it;
        projects.erase(oldest);
    }
    // (a folder that cannot be written - made read-only, full - would give a fresh set of tries with every restart:
    // said once, where it is kept - review 5 SEC6)
    if(!device_state_write(kLockFile, state) && !locks_unwritten_said_) {
        locks_unwritten_said_ = true;
        HML_WARN("users: wrong PINs and locks cannot be kept in %s (%s): a restart gives new tries", device_state_dir().c_str(), kLockFile);
        security_note("user", "", "", "login locks cannot be written: a restart gives new tries");
    }
}

int Users::failures_left(const std::string& name) const
{
    for(const Lock& l : locks_) if(same_name(l.name, name)) return std::max(0, max_failures_ - l.failures);
    return max_failures_;
}

int Users::locked_for(const std::string& name) const
{
    for(const Lock& l : locks_) {
        if(!same_name(l.name, name) || !l.locked) continue;
        const int32_t left = static_cast<int32_t>(l.until_ms - now());
        return left > 0 ? (left + 999) / 1000 : 0;
    }
    return 0;
}

void Users::set_current(const std::string& name, int level)
{
    name_ = name;
    level_ = level;
    login_at_ms_ = now();
    update_tags();
    ui().refresh_access();
}

bool Users::preview_as(const std::string& name)
{
    if(name.empty()) { if(enabled_) set_current("", 0); return true; }
    const auto it = std::find_if(list_.begin(), list_.end(), [&](const UserInfo& u) { return same_name(u.name, name); });
    if(!enabled_ || it == list_.end()) return false;
    set_current(it->name, it->level);
    if(ui().current_screen().value_or("") == kLoginScreen) finish_login(true);
    return true;
}

unsigned long long Users::hash_rounds_done() { return s_rounds.load(); }

// A login takes the same work however it ends (review 5 SEC3): a name nobody has and a user who is locked answered
// at once, a wrong PIN after the slow hash - the time told them apart. Those two now compute the hash of the slowest
// PIN of the list as well (a list written plainly in project.json has none: nothing is slow there, for anybody).
void Users::burn_like_a_login(const std::string& pin) const
{
    int rounds = 0;
    for(const UserInfo& u : list_) if(u.pin.kind == UserSecret::Kind::Pbkdf2) rounds = std::max(rounds, u.pin.rounds);
    if(rounds > 0) (void)pbkdf2_hex(pin, "0123456789abcdef", rounds);
}

Users::LoginResult Users::login(const std::string& name, const std::string& pin, int* wait_s)
{
    if(wait_s) *wait_s = 0;
    if(!enabled_) return LoginResult::UnknownUser;
    auto it = std::find_if(list_.begin(), list_.end(), [&](const UserInfo& u) { return same_name(u.name, name); });
    if(it == list_.end()) { burn_like_a_login(pin); return LoginResult::UnknownUser; }
    Lock& lock = lock_of(it->name);
    if(lock.locked) {
        int32_t left = static_cast<int32_t>(lock.until_ms - now());
        if(left > 0) { burn_like_a_login(pin); if(wait_s) *wait_s = (left + 999) / 1000; return LoginResult::Locked; }
        lock.locked = false;                                   // the lock has run out: a fresh set of tries
        lock.failures = 0;
    }
    // (a user whose PIN is kept in a quicker form than another's - the form up to 0.8 beside PBKDF2: the slow one too)
    if(it->pin.kind != UserSecret::Kind::Pbkdf2 || std::any_of(list_.begin(), list_.end(), [&](const UserInfo& u) { return u.pin.kind == UserSecret::Kind::Pbkdf2 && u.pin.rounds > it->pin.rounds; }))
        burn_like_a_login(pin);
    if(!it->pin.matches(pin)) {
        lock.failures++;
        if(lock.failures >= max_failures_) {
            // each lock in a row is twice as long (up to an hour): a fixed one left 5 tries a minute without end
            lock.locked = true;
            const int secs = std::min(3600, lock_s_ << std::min(lock.locks, 10));
            lock.locks++;
            lock.until_ms = now() + static_cast<uint32_t>(secs) * 1000u;
            if(wait_s) *wait_s = secs;
            HML_WARN("users: '%s' is locked for %d s after %d wrong PINs", it->name.c_str(), secs, lock.failures);
            operation_log().record("user", it->name, "", "locked");
            save_locks();
            return LoginResult::Locked;
        }
        HML_WARN("users: wrong PIN for '%s' (%d of %d)", it->name.c_str(), lock.failures, max_failures_);
        operation_log().record("user", it->name, "", "login failed");
        save_locks();
        return LoginResult::WrongPin;
    }
    lock.failures = 0;
    lock.locks = 0;
    save_locks();
    // A hash in the form up to 0.8 (one SHA-256), or with fewer rounds than are written now: the PIN is known at this
    // moment, so it is kept anew - where the list is the device's own (a list of project.json is the designer's: it
    // writes the new form when a PIN is set there).
    if(local_ && !it->pin.current()) {
        const UserSecret before = it->pin;
        it->pin = UserSecret::make(pin);
        if(const std::string err = save_local(); !err.empty()) { it->pin = before; HML_WARN("users: the PIN of '%s' is not kept in the new form: %s", it->name.c_str(), err.c_str()); }
        else HML_INFO("users: the PIN of '%s' is now kept in the slow form (PBKDF2)", it->name.c_str());
    }
    if(level_ > 0 && !same_name(name_, it->name)) logout("logout");
    set_current(it->name, it->level);
    HML_INFO("users: '%s' logged in (level %d %s)", name_.c_str(), level_, level_name(level_).c_str());
    operation_log().record("user", name_, "", "login");
    return LoginResult::Ok;
}

// Whose card a code is. The cards of a list written on the device share one salt: a scan costs one slow hash,
// not one for every user with a card (every barcode that is read comes through here).
UserInfo* Users::card_user(const std::string& code)
{
    std::map<std::string, std::string> done;                  // rounds + salt -> the hash of this code
    const std::string text = "card:" + code;
    for(UserInfo& u : list_) {
        if(!u.has_card()) continue;
        if(u.card.kind != UserSecret::Kind::Pbkdf2) { if(u.card.matches(text)) return &u; continue; }
        const std::string key = std::to_string(u.card.rounds) + "$" + u.card.salt;
        auto d = done.find(key);
        if(d == done.end()) d = done.emplace(key, pbkdf2_hex(text, u.card.salt, u.card.rounds)).first;
        if(!d->second.empty() && same_secret(d->second, u.card.hash)) return &u;
    }
    return nullptr;
}

void Users::card_refill()
{
    if(card_spent_ <= 0) { card_spent_ = 0; card_spent_ms_ = now(); return; }
    const uint32_t back = (now() - card_spent_ms_) / static_cast<uint32_t>(kCardEveryMs);
    if(back == 0) return;
    card_spent_ = std::max(0, card_spent_ - static_cast<int>(std::min<uint32_t>(back, static_cast<uint32_t>(kCardFree))));
    card_spent_ms_ += back * static_cast<uint32_t>(kCardEveryMs);
    if(card_spent_ == 0) card_slow_said_ = false;
}

bool Users::card_check_ready()
{
    if(!enabled_ || std::none_of(list_.begin(), list_.end(), [](const UserInfo& u) { return u.has_card(); })) return true;   // (no card to guess)
    card_refill();
    return card_spent_ < kCardFree;
}

Users::CardResult Users::login_card(const std::string& code)
{
    if(!enabled_ || code.empty()) return CardResult::NotACard;
    UserInfo* it = card_user(code);
    if(!it) {
        // nobody's card: an ordinary scan - or a card that is tried. Counted (see kCardFree), the code itself never kept.
        if(std::any_of(list_.begin(), list_.end(), [](const UserInfo& u) { return u.has_card(); })) {
            card_refill();
            if(card_spent_ == 0) card_spent_ms_ = now();
            card_spent_++;
            if(card_spent_ >= kCardFree && !card_slow_said_) {
                card_slow_said_ = true;
                HML_WARN("users: %d codes in a row that are nobody's card: from now on one code every %d s is looked at (cards and scans wait their turn; the PIN logs in as always)",
                         card_spent_, kCardEveryMs / 1000);
                operation_log().record("user", "", "", "card login slowed: " + std::to_string(card_spent_) + " codes that are no card");
            }
        }
        return CardResult::NotACard;
    }
    if(local_ && !it->card.current()) {                        // (kept anew in the slow form, as a PIN at its login)
        const UserSecret before = it->card;
        std::string salt;
        for(const UserInfo& u : list_) if(u.card.current()) salt = u.card.salt;
        it->card = UserSecret::make("card:" + code, salt);
        if(!save_local().empty()) it->card = before;
    }
    if(it->level > card_max_level_) {
        HML_WARN("users: the card of '%s' (level %d) is not enough above level %d: log in with the PIN", it->name.c_str(), it->level, card_max_level_);
        operation_log().record("user", it->name, "", "card refused (level)");
        return CardResult::TooHigh;
    }
    if(level_ > 0 && !same_name(name_, it->name)) logout("logout");
    set_current(it->name, it->level);
    HML_INFO("users: '%s' logged in with a card (level %d %s)", name_.c_str(), level_, level_name(level_).c_str());
    operation_log().record("user", name_, "", "login (card)");
    if(ui().current_screen().value_or("") == kLoginScreen) finish_login(true);
    return CardResult::Ok;
}

void Users::await_card(const std::string& name)
{
    card_for_ = name;
    card_until_ = now() + 30000;
}

std::string Users::awaiting_card()
{
    if(!card_for_.empty() && static_cast<int32_t>(card_until_ - now()) <= 0) card_for_.clear();
    return card_for_;
}

std::string Users::take_card(const std::string& code)
{
    const std::string name = awaiting_card();
    card_for_.clear();
    if(name.empty()) return "";
    const std::string err = set_card(name, code);
    return err.empty() ? "The card is now '" + name + "''s." : err;
}

std::string Users::set_card(const std::string& name, const std::string& code)
{
    auto it = std::find_if(list_.begin(), list_.end(), [&](const UserInfo& u) { return same_name(u.name, name); });
    if(it == list_.end()) return "no user '" + name + "'";
    if(!code.empty()) {
        if(code.size() < 4) return "too short to be a card";
        if(const UserInfo* other = card_user(code); other && other != &*it) return "the card is '" + other->name + "''s already";
        std::string salt;                                        // (one salt for the cards of the list: card_user)
        for(const UserInfo& u : list_) if(&u != &*it && u.card.current()) salt = u.card.salt;
        it->card = UserSecret::make("card:" + code, salt);
    }
    else it->card = UserSecret();
    const std::string err = save_local();
    if(!err.empty()) return err;
    local_ = true;
    operation_log().record("user", it->name, "", code.empty() ? "card removed" : "card registered");
    return "";
}

void Users::logout(const char* reason)
{
    if(level_ == 0) return;
    HML_INFO("users: '%s' logged out (%s)", name_.c_str(), reason);
    operation_log().record("user", name_, "", reason);        // (recorded under the user who leaves)
    set_current("", 0);
    // #729: an automatic logout is said - it closed what was open (a keyboard, a question) and nobody pressed anything:
    // on the login screen in its message line, else in a band for a few seconds
    const bool by_itself = std::string(reason) == "auto logout";
    const char* said = "Logged out: nothing was operated for a while.";
    // a screen the operator may no longer see is closed
    std::string cur = ui().current_screen().value_or("");
    if(!cur.empty() && cur != kLoginScreen && ui().screen_level(cur) > 0) {
        ui().clear_history();
        if(!home_.empty() && ui().screen_level(home_) == 0) ui().show_screen(home_, "none", true);
        else {
            request_login(ui().screen_level(home_.empty() ? cur : home_), home_.empty() ? cur : home_, "none");
            if(by_itself) login_screen_say(said);
            return;
        }
    }
    if(by_itself && ui().current_screen().value_or("") == kLoginScreen) login_screen_say(said);
    else if(by_itself && !cur.empty()) ui().flash(sys_text(said));       // (nothing shown: nobody to tell)
}

void Users::request_login(int required, const std::string& resume_screen, const std::string& anim)
{
    required_ = required;
    resume_ = resume_screen;
    resume_anim_ = anim;
    refresh_login_tags();
    // (no animation when nothing is shown yet: at startup there is no screen to fade from)
    if(ui().current_screen().value_or("") != kLoginScreen) ui().show_screen(kLoginScreen, ui().current_screen() ? "fade" : "none");
}

void Users::finish_login(bool ok)
{
    int req = required_;
    std::string resume = resume_, anim = resume_anim_;
    required_ = 0;
    resume_.clear();
    if(ok && !resume.empty() && level_ >= req) { ui().show_screen(resume, anim, true); return; }
    if(ui().back()) return;
    if(!home_.empty() && (ui().screen_level(home_) == 0 || level_ >= ui().screen_level(home_))) ui().show_screen(home_, "none", true);
}

void Users::poll()
{
    login_tick();
    if(!enabled_ || level_ == 0 || auto_logout_s_ <= 0) return;
    uint32_t limit = static_cast<uint32_t>(auto_logout_s_) * 1000u;
    if(inactive() >= limit && now() - login_at_ms_ >= limit) logout("auto logout");
}

// ================================================================ editing on the device

std::string Users::save_local()
{
    if(store_.empty()) return "no place to store the users";
    json overlay = read_overlay(store_);
    json arr = json::array();
    // (what the project file has in the clear - "pin": "1111", "card": "..." - is hashed here: the device's file never has it)
    std::string card_salt;
    for(const UserInfo& u : list_) if(u.card.current()) card_salt = u.card.salt;
    for(UserInfo& u : list_) {
        if(u.pin.kind == UserSecret::Kind::Plain) u.pin = UserSecret::make(u.pin.hash);
        if(u.card.kind == UserSecret::Kind::Plain) { u.card = UserSecret::make(u.card.hash, card_salt); card_salt = u.card.salt; }
        json o = { { "name", u.name }, { "level", u.level }, { "pin_hash", u.pin.stored() } };
        if(u.has_card()) o["card_hash"] = u.card.stored();
        arr.push_back(std::move(o));
    }
    overlay["users"] = { { "list", arr } };
    std::string err;
    if(!write_file_atomic(store_, json_text(overlay, 2) + "\n", &err)) return err;   // (all or nothing: a power cut keeps the old file)
    local_ = true;
    return "";
}

std::string Users::user_problem(const std::string& name, int level, const std::string& pin) const
{
    if(!enabled_) return "user management is not enabled";
    if(!valid_name(name)) return "name: 1 to 16 letters, digits, _ - . or spaces";
    if(level < 1 || level > max_level()) return "level: 1 to " + std::to_string(max_level());
    if(!pin.empty() && !valid_pin(pin)) return "PIN: 4 to 8 digits";
    auto it = std::find_if(list_.begin(), list_.end(), [&](const UserInfo& u) { return same_name(u.name, name); });
    // Nobody gives more than they have: a user who may open the system settings (system_level) below the
    // highest level raised themselves to Admin, and changed the Admin's PIN. (0 = nobody logged in: the
    // device's own setup, before any user exists or from a test.)
    if(level_ > 0) {
        if(level > level_) return "you cannot give a level above your own (" + std::to_string(level_) + ")";
        if(it != list_.end() && it->level > level_) return "'" + it->name + "' has a higher level than you: only a user of that level or above can change them";
    }
    if(it == list_.end()) {
        if(pin.empty()) return "a new user needs a PIN (4 to 8 digits)";
        if(list_.size() >= kMaxUsers) return "no more than " + std::to_string(kMaxUsers) + " users";
    }
    else {
        const bool was_manager = system_level_ > 0 && it->level >= system_level_;
        const bool others = std::any_of(list_.begin(), list_.end(), [&](const UserInfo& u) { return &u != &*it && u.level >= system_level_; });
        if(was_manager && level < system_level_ && !others) return "'" + it->name + "' is the last user who can open the system settings";
    }
    return "";
}

std::string Users::set_user(const std::string& name, int level, const std::string& pin)
{
    if(const std::string problem = user_problem(name, level, pin); !problem.empty()) return problem;
    auto it = std::find_if(list_.begin(), list_.end(), [&](const UserInfo& u) { return same_name(u.name, name); });
    std::vector<UserInfo> before = list_;
    if(it == list_.end()) {
        UserInfo u;
        u.name = name;
        u.level = level;
        u.pin = UserSecret::make(pin);
        list_.push_back(std::move(u));
        HML_INFO("users: '%s' added (level %d)", name.c_str(), level);
        operation_log().record("user", name, "", "added, level " + std::to_string(level));
    }
    else {
        std::string what;
        if(it->level != level) what = "level " + std::to_string(it->level) + " -> " + std::to_string(level);
        it->level = level;
        if(!pin.empty()) { it->pin = UserSecret::make(pin); what += what.empty() ? "PIN changed" : ", PIN changed"; lock_of(it->name) = Lock{ it->name, 0, 0, false }; save_locks(); }
        if(what.empty()) return "";                            // nothing to change
        HML_INFO("users: '%s' changed (%s)", it->name.c_str(), what.c_str());
        operation_log().record("user", it->name, "", what);
        if(same_name(name_, it->name) && level_ != level) set_current(it->name, level);
    }
    std::string err = save_local();
    if(!err.empty()) { list_ = std::move(before); return err; }
    refresh_login_tags();
    return "";
}

std::string Users::remove_user(const std::string& name)
{
    auto it = std::find_if(list_.begin(), list_.end(), [&](const UserInfo& u) { return same_name(u.name, name); });
    if(it == list_.end()) return "no such user";
    if(level_ > 0 && it->level > level_) return "'" + it->name + "' has a higher level than you: only a user of that level or above can remove them";
    const bool others = std::any_of(list_.begin(), list_.end(), [&](const UserInfo& u) { return &u != &*it && u.level >= system_level_; });
    if(system_level_ > 0 && it->level >= system_level_ && !others) return "'" + it->name + "' is the last user who can open the system settings";
    std::vector<UserInfo> before = list_;
    std::string removed = it->name;
    list_.erase(it);
    std::string err = save_local();
    if(!err.empty()) { list_ = std::move(before); return err; }
    HML_INFO("users: '%s' removed", removed.c_str());
    operation_log().record("user", removed, "", "removed");
    if(same_name(name_, removed)) logout("removed");
    refresh_login_tags();
    return "";
}

Users& users()
{
    static Users inst;
    return inst;
}

} // namespace hml
