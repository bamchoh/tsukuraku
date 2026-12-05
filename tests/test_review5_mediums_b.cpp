// Review 5 (issue #434), the medium findings of usability and performance: a PIN typed once and blind (U4), the lock of
// the login that did not count (U1), the badge that stayed open over the page (U6), the stale look that could not be
// read (U5), Modbus asking once per item (PCP3), a table at its limits (PCP5).
#include <doctest.h>
#include "jsonutil.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "users.hpp"
#include "util.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_review5b_test_" + std::to_string(n++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir / "screens");
    }
    ~TempDir() { std::error_code ec; fs::remove_all(dir, ec); }
    std::string path(const std::string& rel) const { return (dir / rel).generic_string(); }
    std::string write(const std::string& rel, const std::string& text)
    {
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
        return path(rel);
    }
};

std::string tagstr(const std::string& name) { Tag* t = tags().find(name); return t ? t->get().format() : std::string("<none>"); }
double tagnum(const std::string& name) { Tag* t = tags().find(name); return t ? t->get_number() : -999; }

// a clock of the users the test moves by hand
struct Clock {
    uint32_t now = 1000, inactive = 0;
    void install() { users().set_clock([this] { return now; }, [this] { return inactive; }); }
};

void keypad(const std::string& pin)
{
    for(char c : pin) ui().call_action("user.key", std::string(1, c));
    ui().call_action("user.key", "OK");
}

// the widget whose label says `text`, on the screen shown (nullptr: none)
lv_obj_t* with_text(lv_obj_t* root, const std::string& text)
{
    if(lv_obj_check_type(root, &lv_label_class) && text == lv_label_get_text(root)) return lv_obj_get_parent(root);
    for(uint32_t i = 0; i < lv_obj_get_child_count(root); i++)
        if(lv_obj_t* hit = with_text(lv_obj_get_child(root, static_cast<int32_t>(i)), text)) return hit;
    return nullptr;
}

const char* kUsersProject = R"json({
    "start_screen": "main",
    "users": { "max_failures": 3, "lock_s": 30,
               "list": [ { "name": "op", "level": 1, "pin": "1111" }, { "name": "admin", "level": 3, "pin": "0000" } ] },
    "screens": [ { "name": "main", "children": [ { "type": "label", "text": "main" } ] } ] })json";

// the fields of System > Users as a person types them
void users_form(const char* name, int level, const char* pin, const char* again)
{
    TagGuardPass person;
    tags().find("sys.users.name")->set_string(name, nullptr);
    tags().find("sys.users.level")->set_number(level - 1, nullptr);
    tags().find("sys.users.pin")->set_string(pin, nullptr);
    tags().find("sys.users.pin2")->set_string(again, nullptr);
}

} // namespace

// ================================================================ U4: a PIN is typed twice, and asked about

TEST_CASE("review 5 U4: System > Users takes a new PIN only when it is typed twice the same, and asks before it saves a PIN that opens the system settings")
{
    Runtime rt;
    TempDir tmp;
    Project p;
    REQUIRE(p.load(tmp.write("project.json", kUsersProject)));
    REQUIRE(p.build_screens() == 1);
    SystemSettings& sys = system_settings();
    REQUIRE(sys.page("users") != nullptr);
    REQUIRE(users().login("admin", "0000") == Users::LoginResult::Ok);
    REQUIRE(ui().show_screen("__system_users", "none"));
    const std::string local = tmp.path("project.local.json");

    // ---- a slip in one of the two: nothing is saved, and the page says why
    users_form("admin", 3, "4321", "4312");
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status") == "The two PINs are not the same. Type the new PIN twice.");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.name") == "admin");                  // what was typed stays - but never a PIN
    CHECK(tagstr("sys.users.pin") == "");
    CHECK(tagstr("sys.users.pin2") == "");
    users_form("admin", 3, "4321", "");                          // typed once, as before the fix
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status").find("a second time") != std::string::npos);
    CHECK(tagnum("sys.users.ask") == 0);
    users_form("admin", 3, "", "4321");
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status") == "The two PINs are not the same. Type the new PIN twice.");
    users().logout();
    CHECK(users().login("admin", "4321") == Users::LoginResult::WrongPin);
    REQUIRE(users().login("admin", "0000") == Users::LoginResult::Ok);
    CHECK_FALSE(fs::exists(local));

    // ---- twice the same, for a user who opens the system settings: a question first, with what it means
    users_form("admin", 3, "4321", "4321");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 1);
    const std::string q = tagstr("sys.users.ask_text");
    CHECK(q.find("Change the PIN of 'admin'?") != std::string::npos);
    CHECK(q.find("You will need this PIN to open the system settings.") != std::string::npos);
    CHECK(q.find("From now on this device keeps its own list of users") != std::string::npos);   // (the first change on the device)
    CHECK_FALSE(fs::exists(local));                              // nothing yet
    sys.command("users", "save_no");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.status") == "Nothing was changed.");
    CHECK_FALSE(fs::exists(local));
    CHECK_FALSE(users().local_list());
    sys.command("users", "save_yes");                            // (a "yes" with no question open does nothing)
    CHECK_FALSE(fs::exists(local));

    users_form("admin", 3, "4321", "4321");
    sys.command("users", "save");
    sys.command("users", "save_yes");
    CHECK(tagstr("sys.users.status") == "'admin' changed.");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(users().local_list());
    users().logout();
    CHECK(users().login("admin", "0000") == Users::LoginResult::WrongPin);
    REQUIRE(users().login("admin", "4321") == Users::LoginResult::Ok);

    // ---- a user below the system level, on a device that has its own list already: saved at once (typed twice all the same)
    users_form("op", 1, "2468", "2468");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.status") == "'op' changed.");
    users_form("op", 2, "", "");                                 // the level alone: no PIN, no question
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status") == "'op' changed.");

    // ---- adding a user of the system level asks too (the note about the device's own list is said once only)
    users_form("boss", 3, "7531", "7531");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 1);
    CHECK(tagstr("sys.users.ask_text").find("Add 'boss' with this PIN?") != std::string::npos);
    CHECK(tagstr("sys.users.ask_text").find("From now on") == std::string::npos);
    // (what cannot be saved is refused before the question, not after it)
    users_form("bo$$", 3, "7531", "7531");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.status").find("name:") == 0);

    // ---- the page has the second field and the question
    std::string page;
    for(const json& s : sys.screens(480, 320)) if(jstr(s, "name", "") == "__system_users") page = s.dump();
    CHECK(page.find("sys.users.pin2") != std::string::npos);
    CHECK(page.find("users:save_yes") != std::string::npos);
    CHECK(page.find("users:save_no") != std::string::npos);
}

TEST_CASE("review 5 U4: the first change of the users on a device says, before it is saved, that the device keeps its own list from then on")
{
    Runtime rt;
    TempDir tmp;
    Project p;
    REQUIRE(p.load(tmp.write("project.json", kUsersProject)));
    REQUIRE(p.build_screens() == 1);
    SystemSettings& sys = system_settings();
    REQUIRE(users().login("admin", "0000") == Users::LoginResult::Ok);
    REQUIRE(ui().show_screen("__system_users", "none"));

    users_form("nina", 1, "8642", "8642");                       // not a user of the system level: asked because it is the first change
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 1);
    CHECK(tagstr("sys.users.ask_text").find("Add 'nina'?") != std::string::npos);
    CHECK(tagstr("sys.users.ask_text").find("From now on this device keeps its own list of users") != std::string::npos);
    CHECK(tagstr("sys.users.ask_text").find("system settings") == std::string::npos);
    sys.command("users", "save_no");
    sys.command("users", "delete", "1");                         // deleting is a change as well
    CHECK(tagstr("sys.users.confirm_text").find("From now on this device keeps its own list of users") != std::string::npos);
    sys.command("users", "delete_yes");
    CHECK(users().local_list());
    sys.command("users", "delete", "1");
    CHECK(tagstr("sys.users.confirm_text").find("From now on") == std::string::npos);
    sys.command("users", "delete_no");
}

// ================================================================ U1: the lock of the login

TEST_CASE("review 5 U1: the login screen counts a lock down, ends it, and says it as soon as the locked user is chosen")
{
    Runtime rt;
    TempDir tmp;
    Clock clock;
    Project p;
    REQUIRE(p.load(tmp.write("project.json", kUsersProject)));
    clock.install();
    REQUIRE(p.build_screens() == 1);
    CHECK_FALSE(ui().show_screen("__system", "none"));
    REQUIRE(ui().current_screen().value_or("") == "__login");

    ui().call_action("user.select", "2");
    keypad("9991");
    CHECK(tagstr("sys.login.message") == "Wrong PIN. 2 more tries.");
    keypad("9992");
    CHECK(tagstr("sys.login.message") == "Wrong PIN. 1 more try.");
    CHECK(tagnum("sys.login.locked") == 0);
    keypad("9993");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 30 s.");
    CHECK(tagnum("sys.login.locked") == 1);

    // it counts (it was written once, at the press of OK, and stayed)
    clock.now += 3000;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 27 s.");
    // the keys are shown as not usable, and type nothing
    rt.advance(50);
    lv_obj_t* five = with_text(lv_screen_active(), "5");
    lv_obj_t* ok = with_text(lv_screen_active(), "OK");
    REQUIRE(five != nullptr);
    REQUIRE(ok != nullptr);
    CHECK(lv_obj_has_state(five, LV_STATE_DISABLED));
    CHECK(lv_obj_has_state(ok, LV_STATE_DISABLED));
    ui().call_action("user.key", "5");
    CHECK(tagstr("sys.login.pin") == "PIN");

    // another user is not locked; back at the locked one the lock is said at once - not after four digits and OK
    ui().call_action("user.select", "1");
    CHECK(tagnum("sys.login.locked") == 0);
    CHECK(tagstr("sys.login.message").find("Locked") == std::string::npos);
    rt.advance(50);
    CHECK_FALSE(lv_obj_has_state(five, LV_STATE_DISABLED));
    ui().call_action("user.select", "2");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 27 s.");
    CHECK(tagnum("sys.login.locked") == 1);

    // the lock ends: the text goes, the keys come back, the right PIN logs in
    clock.now += 26500;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 1 s.");
    clock.now += 600;
    users().poll();
    CHECK(tagstr("sys.login.message").find("Locked") == std::string::npos);
    CHECK(tagnum("sys.login.locked") == 0);
    rt.advance(50);
    CHECK_FALSE(lv_obj_has_state(five, LV_STATE_DISABLED));

    // the next lock in a row is twice as long: the screen shows the real time
    keypad("9994"); keypad("9995"); keypad("9996");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 60 s.");
    clock.now += 1000;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 59 s.");
    clock.now += 60000;
    users().poll();
    keypad("9997"); keypad("9998"); keypad("9999");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 2 min 0 s.");
    clock.now += 1000;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 1 min 59 s.");
    clock.now += 120000;
    users().poll();
    keypad("0000");
    CHECK(users().level() == 3);
    CHECK(ui().current_screen().value_or("") == "__system");
}

TEST_CASE("review 5 U1 / U4: the new texts of the login and of System > Users are in every language")
{
    const char* texts[] = {
        "Locked. Try again in 12 s.", "Locked. Try again in 2 min 5 s.", "Wrong PIN. 1 more try.", "Wrong PIN. 3 more tries.",
        "The two PINs are not the same. Type the new PIN twice.", "Type the new PIN a second time, under Again: it is not shown while it is typed.",
        "Change the PIN of 'admin'?", "Add 'boss' with this PIN?", "Change 'op'?", "Add 'nina'?", "You will need this PIN to open the system settings.",
        "From now on this device keeps its own list of users: the users of a project that is sent later are not used.", "Nothing was changed.", "Again",
        "Change the level, or type a new PIN twice, then press Save. An empty PIN keeps the old one.",
        "Its level is above 2: the card alone will not log it in (the PIN will).",
    };
    for(const char* lang : { "ja", "de", "zh" }) {
        set_system_language(lang);
        for(const char* t : texts) { CAPTURE(lang); CAPTURE(t); CHECK(sys_text(t) != t); }
        CHECK(sys_text("Locked. Try again in 2 min 5 s.").find('5') != std::string::npos);
        CHECK(sys_text("Change the PIN of 'admin'?").find("admin") != std::string::npos);
    }
    // (one try is not "1 more tries", in the languages that tell one from many)
    set_system_language("de");
    CHECK(sys_text("Wrong PIN. 1 more try.").find("Versuche") == std::string::npos);
    CHECK(sys_text("Wrong PIN. 2 more tries.").find("Versuche") != std::string::npos);
    set_system_language("en");
}
