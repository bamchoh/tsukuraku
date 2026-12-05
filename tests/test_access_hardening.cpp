// Review 4, the low findings about who gets in (issue #417): how PINs and cards are kept, locks over a restart, the
// keys of the login screen, a project.local.json that came with a folder, the keys of a keyboard in a kiosk, logs that
// forget at once, projects with too many widgets, the budget of security.log over a restart.
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "capabilities.hpp"
#include "check.hpp"
#include "deploy_service.hpp"
#include "device_state.hpp"
#include "logdb.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "scanner.hpp"
#include "system_settings.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "window_mode.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#  include <windows.h>
#  include <aclapi.h>
#endif

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct Dir {
    fs::path dir;
    Dir()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_access_test_" + std::to_string(n++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xffff)));
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir / "project");
    }
    ~Dir() { device_state_set_dir(""); std::error_code ec; fs::remove_all(dir, ec); }
    std::string write(const std::string& rel, const std::string& text) const
    {
        fs::create_directories((dir / rel).parent_path());
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
        return (dir / rel).generic_string();
    }
    std::string read(const std::string& rel) const
    {
        std::ifstream f(dir / rel, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }
    std::string path(const std::string& rel) const { return (dir / rel).generic_string(); }
    // the device's data folder (as --data-dir): what it keeps about itself
    void device() const { device_state_set_dir(path("keys")); }
};

std::string tagstr(const std::string& name) { Tag* t = tags().find(name); return t ? t->get().format() : std::string("<none>"); }

struct Clock {
    uint32_t now = 1000, inactive = 0;
    void install() { users().set_clock([this] { return now; }, [this] { return inactive; }); }
};

const char* kUsers = R"json({ "levels": ["Operator", "Maintenance", "Admin"], "max_failures": 3, "lock_s": 30, "auto_logout_s": 0,
    "list": [ { "name": "op", "level": 1, "pin": "1111" }, { "name": "admin", "level": 3, "pin": "0000" } ] })json";

bool has(const std::vector<CheckProblem>& l, const std::string& part)
{
    return std::any_of(l.begin(), l.end(), [&](const CheckProblem& p) { return p.line().find(part) != std::string::npos; });
}

} // namespace

TEST_SUITE("security") {

// ================================================================ SEC25: how a PIN is kept

TEST_CASE("users: a PIN is kept with PBKDF2 and a salt; the form before is still read (review 4 SEC25)")
{
    const auto t0 = std::chrono::steady_clock::now();
    const UserSecret s = UserSecret::make("1234");
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    MESSAGE("PBKDF2-HMAC-SHA256, " << UserSecret::kRounds << " rounds: " << ms << " ms here");
    CHECK(UserSecret::kRounds >= 20000);
    CHECK(s.stored().rfind("pbkdf2-sha256$" + std::to_string(UserSecret::kRounds) + "$", 0) == 0);
    CHECK(s.matches("1234"));
    CHECK_FALSE(s.matches("1235"));
    CHECK(s.current());
    CHECK(UserSecret::make("1234").stored() != s.stored());              // another salt each time
    // read back
    const UserSecret r = UserSecret::parse(s.stored());
    CHECK(r.kind == UserSecret::Kind::Pbkdf2);
    CHECK(r.matches("1234"));
    // a known answer (RFC 7914, section 11: "passwd" / "salt", 1 round - the first 32 bytes), so that what is written
    // here can be checked anywhere
    CHECK_FALSE(UserSecret::parse("pbkdf2-sha256$1$salt$55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc").matches("passwd"));   // (fewer rounds than are read)
    const UserSecret k = UserSecret::parse("pbkdf2-sha256$4096$salt$c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    CHECK(k.matches("password"));                                        // (RFC 6070's vector with SHA-256)
    // the form up to 0.8: one SHA-256 of "<salt>:<pin>"
    const UserSecret old = UserSecret::parse("abcd$" + Users::hash_pin("abcd", "4321"));
    CHECK(old.kind == UserSecret::Kind::Sha256);
    CHECK(old.matches("4321"));
    CHECK_FALSE(old.matches("4322"));
    CHECK_FALSE(old.current());
    // what is neither: not a PIN. Rounds a file cannot ask for (minutes of work for each login, or none)
    for(const char* bad : { "", "x$y", "pbkdf2-sha256$20000$salt$abc", "pbkdf2-sha256$999999999$s$c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a",
                            "pbkdf2-sha256$0$s$c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a", "md5$1$s$c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a" }) {
        CAPTURE(bad);
        CHECK(UserSecret::parse(bad).empty());
    }
}

TEST_CASE("users: a hash in the old form logs in as before; the device's own list is written anew at that login (review 4 SEC25)")
{
    Runtime rt;
    Dir d;
    const std::string old_hash = "abcd$" + Users::hash_pin("abcd", "4321"), old_card = "ef01$" + Users::hash_pin("ef01", "card:04A1B2C3");
    json section = json::parse(R"({ "levels": ["A", "B"], "card_max_level": 2, "list": [ { "name": "old", "level": 2, "pin_hash": ")" + old_hash + R"(" } ] })");
    // ---- the list of project.json (the designer's): it logs in, nothing is written on the device
    users().load(&section, nullptr, d.path("project/project.local.json"));
    CHECK(users().login("old", "1111") == Users::LoginResult::WrongPin);
    CHECK(users().login("old", "4321") == Users::LoginResult::Ok);
    CHECK_FALSE(fs::exists(d.dir / "project/project.local.json"));
    // ---- the device's own list (project.local.json), written by a runtime up to 0.8
    d.write("project/project.local.json", R"({ "users": { "list": [ { "name": "old", "level": 2, "pin_hash": ")" + old_hash + R"(", "card_hash": ")" + old_card + R"(" },
        { "name": "other", "level": 1, "pin_hash": ")" + old_hash + R"(" } ] } })");
    auto local = [&] { return json::parse(d.read("project/project.local.json"))["users"]; };
    json l = local();
    users().load(&section, &l, d.path("project/project.local.json"));
    CHECK(users().login("old", "9999") == Users::LoginResult::WrongPin);
    CHECK(local()["list"][0]["pin_hash"] == old_hash);                   // (a wrong PIN changes nothing)
    CHECK(users().login("old", "4321") == Users::LoginResult::Ok);
    l = local();
    CHECK(l["list"][0]["pin_hash"].get<std::string>().rfind("pbkdf2-sha256$", 0) == 0);
    CHECK(l["list"][1]["pin_hash"] == old_hash);                         // (who has not logged in yet stays as they are)
    CHECK(l["list"][0]["card_hash"] == old_card);
    // read again (a restart): the same PIN, now against the slow hash; the card of the old form logs in and is written anew
    users().load(&section, &l, d.path("project/project.local.json"));
    CHECK(users().login("old", "4322") == Users::LoginResult::WrongPin);
    CHECK(users().login("old", "4321") == Users::LoginResult::Ok);
    users().logout("test");
    CHECK(users().login_card("04A1B2C4") == Users::CardResult::NotACard);
    CHECK(users().login_card("04A1B2C3") == Users::CardResult::Ok);
    CHECK(users().name() == "old");
    l = local();
    CHECK(l["list"][0]["card_hash"].get<std::string>().rfind("pbkdf2-sha256$", 0) == 0);
    users().logout("test");
    users().load(&section, &l, d.path("project/project.local.json"));
    CHECK(users().login_card("04A1B2C3") == Users::CardResult::Ok);
    // a second card on the device shares the salt of the first: a scan costs one slow hash, however many cards
    CHECK(users().set_card("other", "0499887766") == "");
    l = local();
    const std::string c0 = l["list"][0]["card_hash"], c1 = l["list"][1]["card_hash"];
    CHECK(c0.substr(0, c0.rfind('$')) == c1.substr(0, c1.rfind('$')));
    CHECK(c0 != c1);
    CHECK(users().set_card("old", "0499887766").find("already") != std::string::npos);
}

// ================================================================ SEC25: the lock over a restart

TEST_CASE("users: wrong PINs and a lock are kept over a restart, in the device's folder - not in the project (review 4 SEC25)")
{
    Runtime rt;
    Dir d;
    Clock clock;
    clock.install();
    d.device();
    const std::string store = d.path("project/project.local.json");
    json cfg = json::parse(kUsers);                                      // 3 tries, 30 s
    users().load(&cfg, nullptr, store);
    CHECK(users().login("op", "9999") == Users::LoginResult::WrongPin);
    CHECK(users().login("op", "9999") == Users::LoginResult::WrongPin);
    CHECK(fs::exists(d.dir / "keys/login_locks.json"));
    CHECK_FALSE(fs::exists(d.dir / "project/project.local.json"));       // (nothing of it in the project)
    // a restart (or a reload): one try is left, not three
    users().load(&cfg, nullptr, store);
    CHECK(users().failures_left("op") == 1);
    int wait = 0;
    CHECK(users().login("op", "9999", &wait) == Users::LoginResult::Locked);
    CHECK(wait == 30);
    // a restart while locked: still locked, the right PIN too
    users().load(&cfg, nullptr, store);
    CHECK(users().login("op", "1111", &wait) == Users::LoginResult::Locked);
    CHECK(wait > 25);
    CHECK(wait <= 30);
    // the next lock in a row is still the longer one
    clock.now += 31000;
    CHECK(users().login("op", "9") == Users::LoginResult::WrongPin);
    users().load(&cfg, nullptr, store);
    CHECK(users().login("op", "9") == Users::LoginResult::WrongPin);
    CHECK(users().login("op", "9", &wait) == Users::LoginResult::Locked);
    CHECK(wait == 60);
    // another user is not touched; a good PIN ends it, and then nothing is kept
    CHECK(users().login("admin", "0000") == Users::LoginResult::Ok);
    clock.now += 61000;
    CHECK(users().login("op", "1111") == Users::LoginResult::Ok);
    users().load(&cfg, nullptr, store);
    CHECK(users().failures_left("op") == 3);
    const json kept = json::parse(d.read("keys/login_locks.json"));
    CHECK(kept["projects"].empty());
    // a lock that somebody wrote for a year: never longer than the longest lock (an hour)
    d.write("keys/login_locks.json", R"({ "projects": { ")" + device_file_key(store) + R"(": { "at": 1, "users": { "op": { "failures": 3, "locks": 1, "until": 99999999999 } } } } })");
    users().load(&cfg, nullptr, store);
    CHECK(users().login("op", "1111", &wait) == Users::LoginResult::Locked);
    CHECK(wait <= 3600);
    users().clear();
}

// ================================================================ SEC25: the keys of the login screen

TEST_CASE("login: its keys are pressed on the login screen only - not by a schedule, a scan or a button of the project (review 4 SEC25)")
{
    Runtime rt;
    Dir d;
    Project p;
    REQUIRE(p.load(d.write("project/project.json", R"json({
        "start_screen": "main", "tags": [ { "name": "x", "type": "int" } ],
        "users": { "levels": ["Operator", "Admin"], "max_failures": 3, "list": [ { "name": "op", "level": 1, "pin": "1111" }, { "name": "boss", "level": 2, "pin": "2222" } ] },
        "scanner": { "on_scan": [ { "action": "call", "fn": "user.select", "arg": "1" }, { "action": "call", "fn": "user.key", "arg": "7" } ] },
        "screens": [ { "name": "main", "children": [
            { "type": "button", "text": "type", "on_click": [ { "action": "call", "fn": "user.select", "arg": "2" }, { "action": "call", "fn": "user.key", "arg": "9" },
                                                              { "action": "call", "fn": "user.key", "arg": "OK" } ] },
            { "type": "button", "text": "login", "on_click": { "action": "login" } } ] } ]
    })json")));
    p.start_logs();
    REQUIRE(p.build_screens() >= 1);
    lv_obj_t* scr = lv_screen_active();
    lv_obj_send_event(lv_obj_get_child(scr, 1), LV_EVENT_CLICKED, nullptr);
    REQUIRE(ui().current_screen().value_or("") == "__login");
    CHECK(tagstr("sys.login.pin") == "PIN");
    // a schedule's "do" and the scanner's "on_scan" (both run as Ui::run_actions)
    const json keys = json::parse(R"([ { "action": "call", "fn": "user.select", "arg": "2" }, { "action": "call", "fn": "user.key", "arg": "1" } ])");
    CHECK(ui().run_actions(keys) == 2);
    CHECK(tagstr("sys.login.pin") == "PIN");
    CHECK(tagstr("sys.login.user") == "Pick a user");
    scanner().scanned("LOT-42");
    CHECK(tagstr("sys.login.pin") == "PIN");
    // a button of a project's screen: three wrong PINs would lock 'boss' out
    for(int i = 0; i < 20; i++) lv_obj_send_event(lv_obj_get_child(scr, 0), LV_EVENT_CLICKED, nullptr);
    CHECK(tagstr("sys.login.pin") == "PIN");
    CHECK(users().failures_left("boss") == 3);
    // a person on the login screen: its own widgets do press the keys
    rt.advance(600);                                                     // (the login screen has faded in)
    std::vector<lv_obj_t*> all{ lv_screen_active() };
    for(size_t i = 0; i < all.size(); i++)
        for(uint32_t k = 0; k < lv_obj_get_child_count(all[i]); k++) all.push_back(lv_obj_get_child(all[i], static_cast<int32_t>(k)));
    bool typed = false;
    for(lv_obj_t* o : all) {
        if(ui().current_screen().value_or("") != "__login") break;
        if(!lv_obj_is_valid(o) || !lv_obj_check_type(o, &lv_button_class)) continue;
        lv_obj_t* label = lv_obj_get_child(o, 0);
        if(!label || !lv_obj_check_type(label, &lv_label_class) || std::string(lv_label_get_text(label)) != "5") continue;
        lv_obj_send_event(o, LV_EVENT_CLICKED, nullptr);
        typed = tagstr("sys.login.pin") == "*";
    }
    CHECK(typed);
    p.stop_logs();
    p.unload();
}

// ================================================================ SEC26: a project.local.json that came with the folder

TEST_CASE("project.local.json: remote viewing from a file this device did not write is not used, and is said (review 4 SEC26)")
{
    Runtime rt;
    Dir d;
    d.device();
    const std::string pj = d.write("project/project.json", R"json({ "tags": [], "remote": { "enabled": true }, "screens": [ { "name": "main", "children": [] } ] })json");
    const std::string local = d.path("project/project.local.json");
    Project p;
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() == nullptr);
    ProjectCapabilities before;
    REQUIRE(project_capabilities_of(pj, before));
    CHECK(before.local.empty());

    // ---- the folder came with its author's file (a zip, a git clone)
    d.write("project/project.local.json", R"({ "remote": { "password": "authors-secret" }, "sound": { "volume": 40 } })");
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() == nullptr);                                  // VNC stays shut
    ProjectCapabilities caps;
    REQUIRE(project_capabilities_of(pj, caps));
    REQUIRE(caps.local.size() == 1);
    CHECK(caps.local[0].find("remote viewing (VNC) allowed, with a password that this device did not set") != std::string::npos);
    CHECK(caps.local[0].find("not used until it is set at System > Remote") != std::string::npos);
    CHECK(caps.local[0].find("it sets: remote, sound.") != std::string::npos);
    CHECK(caps.fingerprint() != before.fingerprint());                   // (the designer asks again)
    CHECK(caps.text().find("Settings that came with the folder") != std::string::npos);
    CHECK(caps.to_json()["local"].size() == 1);
    {   // (a project named without a folder - "project.json" in the current one - is looked at as any other)
        const fs::path was = fs::current_path();
        fs::current_path(d.dir / "project");
        ProjectCapabilities rel;
        const bool ok = project_capabilities_of("project.json", rel);
        fs::current_path(was);
        CHECK(ok);
        CHECK(rel.local.size() == 1);
    }
    CHECK(has(check_project(pj), "project.local.json: \"remote\": remote viewing (VNC) with a password that this device did not set"));

    // ---- another page of the device writes the file (the sound): the author's "remote" is still not this device's
    json overlay = read_overlay(local);
    overlay["sound"]["volume"] = 80;
    REQUIRE(write_file_atomic(local, json_text(overlay, 2) + "\n"));
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() == nullptr);
    CHECK(has(check_project(pj), "that this device did not set"));

    // ---- set at System > Remote (what VncServer::set_local writes): this device's own, used from now on
    overlay = read_overlay(local);
    overlay["remote"] = { { "password", "set-here-1" } };
    REQUIRE(write_file_atomic(local, json_text(overlay, 2) + "\n"));
    REQUIRE(p.load(pj));
    REQUIRE(p.local_remote() != nullptr);
    CHECK(jstr(*p.local_remote(), "password", "") == "set-here-1");
    REQUIRE(project_capabilities_of(pj, caps));
    CHECK(caps.local.empty());
    CHECK(caps.fingerprint() == before.fingerprint());
    CHECK_FALSE(has(check_project(pj), "project.local.json"));
    // (and it stays so when another page writes later)
    overlay = read_overlay(local);
    overlay["sound"]["volume"] = 20;
    REQUIRE(write_file_atomic(local, json_text(overlay, 2) + "\n"));
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() != nullptr);

    // ---- the designer writes its own settings into the file (a serial port of this PC): "remote" is as it was
    overlay = read_overlay(local);
    overlay["drivers"]["plc"]["port"] = "COM7";
    d.write("project/project.local.json", overlay.dump(2) + "\n");
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() != nullptr);

    // ---- "remote" edited by hand afterwards (or the file replaced by one from elsewhere): not this device's any more
    d.write("project/project.local.json", R"({ "remote": { "password": "swapped-in" } })");
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() == nullptr);

    // ---- a device that does not know its data folder keeps nothing and uses no such "remote"
    device_state_set_dir("");
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() == nullptr);
    p.unload();
}

TEST_CASE("project.local.json: a device that had remote viewing before this rule keeps it - once, for its deployed project (review 4 SEC26)")
{
    Runtime rt;
    Dir d;
    const std::string pj = d.write("project/project.json", R"json({ "tags": [], "remote": { "enabled": true }, "screens": [ { "name": "main", "children": [] } ] })json");
    const std::string local = d.write("project/project.local.json", R"({ "remote": { "password": "set-long-ago" } })");
    Project p;
    // a new device (no data folder yet): nothing is taken over
    d.device();
    local_settings_adopt(local, true);
    CHECK_FALSE(fs::exists(d.dir / "keys"));
    REQUIRE(p.load(pj));
    CHECK(p.local_remote() == nullptr);
    // a device that lived before (its folder is there), a project that is not in <runtime>/projects: not taken over
    fs::create_directories(d.dir / "keys");
    {
        Dir other;
        other.device();
        fs::create_directories(other.dir / "keys");
        local_settings_adopt(local, false);
        REQUIRE(p.load(pj));
        CHECK(p.local_remote() == nullptr);
    }
    // ... its deployed project: taken over
    d.device();
    local_settings_adopt(local, true);
    REQUIRE(p.load(pj));
    REQUIRE(p.local_remote() != nullptr);
    // once: a file that appears later is not
    const std::string pj2 = d.write("project2/project.json", R"json({ "tags": [], "remote": { "enabled": true }, "screens": [ { "name": "main", "children": [] } ] })json");
    const std::string local2 = d.write("project2/project.local.json", R"({ "remote": { "password": "came-later" } })");
    local_settings_adopt(local2, true);
    REQUIRE(p.load(pj2));
    CHECK(p.local_remote() == nullptr);
    p.unload();
}

// ================================================================ SEC29: F11 and Esc

TEST_CASE("keys: Esc does nothing in full screen, cancels the edit of a text field, quits in a window - and that is recorded (review 4 SEC29)")
{
    Runtime rt;
    Dir d;
    bool full = false;
    window_mode_bind({ [] { return true; }, [&] { return full; }, [&](bool on) { full = on; return true; } });
    // ---- started in a window (a developer's PC): as it was
    window_mode_start(nullptr, "", -1);
    CHECK_FALSE(window_mode_kiosk());
    CHECK(window_key_esc(true, false) == EscKey::Nothing);               // full screen: never
    CHECK(window_key_esc(true, true) == EscKey::Nothing);
    CHECK(window_key_esc(false, true) == EscKey::CancelEdit);            // a text field is edited: the edit is cancelled
    CHECK(window_key_esc(false, false) == EscKey::Quit);
    CHECK(window_key_f11(false));
    CHECK(window_key_f11(true));
    // the quit is in the operation log
    json cfg = json::parse(R"({ "path": "operation.db", "retention_days": 0 })");
    REQUIRE(operation_log().load(&cfg, d.path("project")));
    window_quit_record();
    const std::vector<Operation> rows = operation_log().query();
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].kind == "system");
    CHECK(rows[0].target == "runtime");
    CHECK(rows[0].new_value == "quit (Esc or the window closed)");
    operation_log().clear();

    // ---- started in full screen (the device's setting): a kiosk
    const json kept = json::parse(R"({ "fullscreen": true })");
    json users_cfg = json::parse(kUsers);
    for(int how = 0; how < 2; how++) {
        full = false;
        if(how == 0) window_mode_start(&kept, "", -1);                   // System > Display, kept
        else window_mode_start(nullptr, "", 1);                          // --fullscreen
        CHECK(full);
        CHECK(window_mode_kiosk());
        // without "users" nothing is restricted, here as everywhere
        users().clear();
        CHECK(window_key_f11(true));
        CHECK(window_key_esc(false, false) == EscKey::Quit);
        // with users: F11 to a window and Esc after it are for who may open the system settings
        users().load(&users_cfg, nullptr, "");
        CHECK(window_key_esc(true, false) == EscKey::Nothing);
        CHECK_FALSE(window_key_f11(true));                               // nobody logged in
        CHECK(window_key_f11(false));                                    // (to full screen: always)
        CHECK(window_key_esc(false, false) == EscKey::Nothing);          // (a window by some other way: Esc still asks)
        CHECK(window_key_esc(false, true) == EscKey::CancelEdit);
        CHECK(users().login("op", "1111") == Users::LoginResult::Ok);    // an operator: no
        CHECK_FALSE(window_key_f11(true));
        CHECK(window_key_esc(false, false) == EscKey::Nothing);
        CHECK(users().login("admin", "0000") == Users::LoginResult::Ok); // who may open the system settings: yes
        CHECK(window_key_f11(true));
        CHECK(window_key_esc(false, false) == EscKey::Quit);
        users().logout("test");
        CHECK_FALSE(window_key_f11(true));
    }
    users().clear();
    window_mode_bind({});
}

// ================================================================ SEC30: logs that forget at once, too many widgets

TEST_CASE("logs: max_rows below 1000 is raised to 1000 and --check says so (review 4 SEC30)")
{
    json j = json::parse(R"({ "max_rows": 1 })");
    CHECK(parse_log_config(&j, "/p", "logs/operation.db", 100000).max_rows == kMinLogRows);
    j = json::parse(R"({ "max_rows": 999 })");
    CHECK(parse_log_config(&j, "/p", "logs/operation.db", 100000).max_rows == kMinLogRows);
    j = json::parse(R"({ "max_rows": 1000 })");
    CHECK(parse_log_config(&j, "/p", "logs/operation.db", 100000).max_rows == 1000);
    j = json::parse(R"({ "max_rows": 0 })");
    CHECK(parse_log_config(&j, "/p", "logs/operation.db", 100000).max_rows == 0);       // no limit
    j = json::parse(R"({})");
    CHECK(parse_log_config(&j, "/p", "logs/operation.db", 100000).max_rows == 100000);

    Runtime rt;
    Dir d;
    const std::string pj = d.write("project/project.json", R"json({ "tags": [ { "name": "x" } ],
        "operation_log": { "max_rows": 1 }, "alarms": { "max_rows": 10, "items": [] }, "data_log": { "max_rows": 50000, "groups": [] },
        "system_log": { "max_rows": 5 }, "screens": [ { "name": "main", "children": [] } ] })json");
    const std::vector<CheckProblem> problems = check_project(pj);
    CHECK(has(problems, "operation_log: max_rows 1: a log keeps at least 1000 rows"));
    CHECK(has(problems, "alarms: max_rows 10"));
    CHECK(has(problems, "system_log: max_rows 5"));
    CHECK_FALSE(has(problems, "data_log: max_rows"));
    Project p;
    REQUIRE(p.load(pj));
    CHECK(p.info().system_log.max_rows == kMinLogRows);
    p.unload();
}

TEST_CASE("widgets: a screen with more than 10 000, a project with more than 100 000 - said at once, not walked (review 4 SEC30)")
{
    Runtime rt;
    Dir d;
    auto screen = [](const std::string& name, int n) {
        std::string s = "{ \"name\": \"" + name + "\", \"children\": [";
        for(int i = 0; i < n; i++) s += i ? ",{\"type\":\"label\",\"text\":\"a\"}" : "{\"type\":\"label\",\"text\":\"a\"}";
        return s + "] }";
    };
    // ---- one screen
    const json big = json::parse(screen("big", static_cast<int>(kMaxScreenWidgets) + 1)), fits = json::parse(screen("fits", 200));
    CHECK(count_widgets(big) == kMaxScreenWidgets + 1);
    CHECK(count_widgets(json::parse(R"({ "children": [ { "children": [ {}, {} ] }, {} ] })")) == 4);
    CHECK_FALSE(ui().add_screen(big, ""));
    CHECK(ui().add_screen(fits, ""));
    d.write("project/screens/big.json", screen("big", static_cast<int>(kMaxScreenWidgets) + 1));
    std::string pj = d.write("project/project.json", R"json({ "tags": [], "screens": [ "screens/big.json", { "name": "main", "children": [ { "type": "label", "txt": "typo" } ] } ] })json");
    auto t0 = std::chrono::steady_clock::now();
    std::vector<CheckProblem> problems = check_project(pj);
    CHECK(has(problems, "screens/big.json: the screen has more than 10000 widgets"));
    CHECK(has(problems, "txt"));                                         // (the other screens are checked as ever)
    CHECK(problems.size() < 10);
    // ---- the project: 53 screens of 2000 (each fits)
    std::string list;
    for(int i = 0; i < 53; i++) {
        d.write("project/screens/s" + std::to_string(i) + ".json", screen("s" + std::to_string(i), 2000));
        list += (i ? ", \"screens/s" : "\"screens/s") + std::to_string(i) + ".json\"";
    }
    pj = d.write("project/project.json", "{ \"tags\": [], \"screens\": [ " + list + " ] }");
    problems = check_project(pj);
    CHECK(has(problems, "the project has more than 100000 widgets: the widgets of \"s50\" and of the screens after it are not checked"));
    CHECK(problems.size() == 1);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    MESSAGE("--check of 10 001 widgets on a screen, then of 106 000 in a project: " << ms << " ms");
}

// ================================================================ security.log: the budget over a restart

TEST_CASE("security.log: what a project may note is counted over restarts - starting again gives no new lines (#417)")
{
    Dir d;
    const fs::path keys = d.dir / "keys";
    security_note_reset();
    deploy_service().open(keys.u8string());
    auto text = [&] { return d.read("keys/security.log"); };
    auto count = [](const std::string& s, const std::string& part) { size_t n = 0; for(size_t at = s.find(part); at != std::string::npos; at = s.find(part, at + 1)) n++; return n; };
    const int64_t t0 = 1800000000000LL;
    security_note_at(t0, "deploy", "designer accepted", "", "pc-7 SHA256:abc (10.0.0.5)");
    for(int i = 0; i < 50; i++) security_note_at(t0 + 1 + i, "project", "data log export refused", "", "\"C:/x" + std::to_string(i) + ".csv\": no");
    CHECK(count(text(), "export refused") == 10);                        // ten an hour
    CHECK(fs::exists(keys / "security.state"));
    // the runtime starts again, 200 times in that hour, and the project asks again each time
    for(int run = 0; run < 200; run++) {
        security_note_reset();                                           // (what the program remembers is gone)
        for(int i = 0; i < 50; i++) security_note_at(t0 + 1000 + run * 100 + i, "project", "data log export refused", "", "\"C:/r" + std::to_string(run) + "_" + std::to_string(i) + ".csv\": no");
    }
    CHECK(count(text(), "export refused") == 10);
    // ... and for a month of restarts every hour: a hundred lines, and that is all
    for(int h = 1; h < 24 * 20; h++) {
        security_note_reset();
        for(int i = 0; i < 20; i++) security_note_at(t0 + h * 3600LL * 1000 + i, "project", "recipe file refused", "", "\"E:/z" + std::to_string(h * 100 + i) + ".csv\": no");
    }
    std::string log = text();
    CHECK(count(log, " refused\t") == 100);
    CHECK(log.find("designer accepted") != std::string::npos);           // what happened before is still there
    CHECK(log.size() < 64 * 1024);
    CHECK(log.find(" in 30 days are noted") != std::string::npos);
    // what the device itself notes is never part of it
    security_note_reset();
    security_note_at(t0 + 24 * 20 * 3600LL * 1000, "keys", "removed", "SHA256:def", "");
    CHECK(text().find("\tkeys\tremoved\tSHA256:def\t") != std::string::npos);
    // after the 30 days: lines again
    security_note_reset();
    security_note_at(t0 + 31 * 24 * 3600LL * 1000, "project", "data log export refused", "", "\"C:/later.csv\": no");
    CHECK(text().find("later.csv") != std::string::npos);
    // a state file that cannot be read gives nothing new
    d.write("keys/security.state", "not json");
    security_note_reset();
    security_note_at(t0 + 31 * 24 * 3600LL * 1000 + 5000, "project", "data log export refused", "", "\"C:/damaged.csv\": no");
    CHECK(text().find("damaged.csv") == std::string::npos);
    deploy_service().open("");
    security_note_reset();
}

// ================================================================ SEC28: the files of the device's data folder

TEST_CASE("deploy.json and what the device keeps about itself: only its owner may read or change them (review 4 SEC28)")
{
    Dir d;
    deploy_service().open(d.path("keys"));
    CHECK(deploy_service().set_port(4999) == "");                        // (writes deploy.json)
    d.device();
    CHECK(device_state_write("login_locks.json", json::object()));
    for(const char* name : { "deploy.json", "login_locks.json" }) {
        CAPTURE(name);
        const fs::path p = d.dir / "keys" / name;
        REQUIRE(fs::exists(p));
#ifdef _WIN32
        // (a file made in a folder took the folder's rights: keys/ next to the program, which other users may write)
        PACL dacl = nullptr;
        PSECURITY_DESCRIPTOR sd = nullptr;
        REQUIRE(GetNamedSecurityInfoW(p.wstring().c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr, &sd) == ERROR_SUCCESS);
        ACL_SIZE_INFORMATION info{};
        REQUIRE(dacl != nullptr);
        REQUIRE(GetAclInformation(dacl, &info, sizeof info, AclSizeInformation));
        CHECK(info.AceCount == 2);                                       // the user the runtime runs as, and SYSTEM
        SECURITY_DESCRIPTOR_CONTROL ctl = 0;
        DWORD rev = 0;
        REQUIRE(GetSecurityDescriptorControl(sd, &ctl, &rev));
        CHECK((ctl & SE_DACL_PROTECTED) != 0);                           // nothing inherited from the folder
        LocalFree(sd);
#else
        CHECK((fs::status(p).permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
#endif
    }
    deploy_service().open("");
}

// ================================================================ review 5

// (SEC3: a name nobody has and a user who is locked answered at once, a wrong PIN after the slow hash)
TEST_CASE("users: a login does the same work whether the user is unknown, locked or the PIN is wrong (review 5 SEC3)")
{
    Runtime rt;
    Dir d;
    Clock clock;
    clock.install();
    json cfg = json::parse(kUsers);                                      // 3 tries, 30 s
    cfg["list"][0] = { { "name", "op" }, { "level", 1 }, { "pin_hash", UserSecret::make("1111").stored() } };
    cfg["list"][1] = { { "name", "admin" }, { "level", 3 }, { "pin_hash", UserSecret::make("0000").stored() } };
    // (one more, kept in the form up to 0.8: a single SHA-256)
    cfg["list"].push_back({ { "name", "old" }, { "level", 1 }, { "pin_hash", "abcd$" + Users::hash_pin("abcd", "4321") } });
    users().load(&cfg, nullptr, d.path("project/project.local.json"));
    auto work = [&](const char* name, const char* pin, Users::LoginResult want) {
        const unsigned long long before = Users::hash_rounds_done();
        CHECK(users().login(name, pin) == want);
        return Users::hash_rounds_done() - before;
    };
    const unsigned long long wrong = work("op", "9999", Users::LoginResult::WrongPin);
    CHECK(wrong == static_cast<unsigned long long>(UserSecret::kRounds));
    CHECK(work("nobody", "9999", Users::LoginResult::UnknownUser) == wrong);
    CHECK(work("old", "9999", Users::LoginResult::WrongPin) == wrong);    // (a user with a quick hash: as slow as the others)
    CHECK(work("op", "9999", Users::LoginResult::WrongPin) == wrong);
    CHECK(work("op", "9999", Users::LoginResult::Locked) == wrong);       // the third: locked now ...
    CHECK(work("op", "1111", Users::LoginResult::Locked) == wrong);       // ... and while it is
    CHECK(work("admin", "0000", Users::LoginResult::Ok) == wrong);
    users().logout("test");
    users().clear();
    users().set_clock(nullptr, nullptr);
}

// (SEC6: a data folder that cannot be written gave a fresh set of tries with every restart, without a word)
TEST_CASE("users: wrong PINs that cannot be kept are said in the log (review 5 SEC6)")
{
    Runtime rt;
    Dir d;
    // the "folder" of the device is a file: nothing can be written into it
    d.write("keys", "not a folder");
    device_state_set_dir(d.path("keys"));
    static std::vector<std::string> lines;
    lines.clear();
    set_log_sink([](LogLevel, const std::string& m) { lines.push_back(m); });
    json cfg = json::parse(kUsers);
    users().load(&cfg, nullptr, d.path("project/project.local.json"));
    CHECK(users().login("op", "9999") == Users::LoginResult::WrongPin);
    CHECK(users().login("op", "9999") == Users::LoginResult::WrongPin);
    set_log_sink(nullptr);
    int said = 0;
    for(const std::string& l : lines) if(l.find("wrong PINs and locks cannot be kept") != std::string::npos) said++;
    CHECK(said == 1);                                                    // (once, not with every wrong PIN)
    users().clear();
}

} // TEST_SUITE
