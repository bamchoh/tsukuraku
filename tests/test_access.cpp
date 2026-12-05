// Who may do what on the device (access.hpp): what an install changes about it, and the tables that say for every
// key of "users" / "system_access" and every section of project.json what it means for the question a device asks
// before it installs a project (review 5 SEC1).
#include <doctest.h>
#include "access.hpp"
#include "capabilities.hpp"
#include "check.hpp"
#include "users.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

using namespace hml;
namespace fs = std::filesystem;

namespace {

const char* kBase = R"json({ "title": "c", "display": { "width": 800, "height": 480 }, "start_screen": "m",
  "tags": [ { "name": "a", "type": "int" } ],
  "users": { "enabled": true, "levels": [ "Operator", "Maintenance", "Admin" ],
             "list": [ { "name": "op", "level": 1, "pin": "1111" }, { "name": "admin", "level": 3, "pin": "9999", "card": "04A1B2C3" } ],
             "system_level": 3, "card_max_level": 1, "auto_logout_s": 300, "max_failures": 5, "lock_s": 60 },
  "system_access": { "hold": "none", "hold_s": 3 },
  "screens": [ { "name": "m", "children": [ { "type": "label", "x": 1, "y": 1, "text": "x" } ] } ] })json";

json base() { return json::parse(kBase); }

std::vector<AccessChange> changes(const json& now, const json& next, const json* local_now = nullptr, const json* local_next = nullptr)
{
    return access_changes(ProjectAccess::of(now, local_now), ProjectAccess::of(next, local_next));
}

bool says(const std::vector<AccessChange>& c, const std::string& part, bool wider)
{
    for(const AccessChange& x : c) if(x.text.find(part) != std::string::npos && x.wider == wider) return true;
    return false;
}

struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_access_test_" + std::to_string(n++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempDir() { std::error_code ec; fs::remove_all(dir, ec); }
    void write(const std::string& rel, const std::string& text) const
    {
        fs::create_directories((dir / rel).parent_path());
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
    }
};

} // namespace

TEST_SUITE("security") {

TEST_CASE("access: a project that adds an administrator with a PIN it knows and lowers system_level widens access; the fingerprint does not see it (review 5 SEC1)")
{
    // (the two projects of the finding)
    const json now = json::parse(R"json({ "title": "c", "tags": [ { "name": "a", "type": "int" } ],
        "users": { "enabled": true, "list": [ { "name": "admin", "level": 3, "pin": "9999" } ], "system_level": 3 } })json");
    const json evil = json::parse(R"json({ "title": "c", "tags": [ { "name": "a", "type": "int" } ],
        "users": { "enabled": true, "list": [ { "name": "admin", "level": 3, "pin": "9999" }, { "name": "pwn", "level": 3, "pin": "0000", "card": "1234567" } ],
                   "system_level": 1, "card_max_level": 3 } })json");
    CHECK(project_capabilities(now).fingerprint() == project_capabilities(evil).fingerprint());   // (what was agreed to once is another question)
    const std::vector<AccessChange> c = changes(now, evil);
    CHECK(access_widens(c));
    CHECK(says(c, "Adds the user pwn (level 3, with a card)", true));
    CHECK(says(c, "System settings: from level 3 -> 1", true));
    CHECK(says(c, "A card alone logs in up to level 2 -> 3", true));
    const std::string q = access_question(c);
    CHECK(q.find("Adds the user pwn") != std::string::npos);
    CHECK(q.find("0000") == std::string::npos);                    // never a PIN ...
    CHECK(q.find("1234567") == std::string::npos);                 // ... nor a card
    // the same project again: nothing changes, nothing is asked
    CHECK(changes(evil, evil).empty());
    CHECK(access_question(changes(evil, evil)).empty());
}

TEST_CASE("access: what only takes away is said and not asked about; what gives is asked about")
{
    const json now = base();
    auto with = [&](const std::function<void(json&)>& edit) { json j = now; edit(j); return changes(now, j); };

    // ---- stricter: passes
    auto c = with([](json& j) { j["users"]["list"].erase(0); });
    CHECK(says(c, "Removes the user op", false));
    CHECK_FALSE(access_widens(c));
    c = with([](json& j) { j["users"]["list"][1]["level"] = 2; j["users"]["system_level"] = 2; });
    CHECK(says(c, "User admin: level 3 -> 2", false));
    CHECK(says(c, "System settings: from level 3 -> 2", true));   // (lower: asked)
    c = with([](json& j) { j["users"]["list"][1].erase("card"); });
    CHECK(says(c, "User admin: the card is removed", false));
    CHECK_FALSE(access_widens(c));
    c = with([](json& j) { j["users"]["auto_logout_s"] = 60; j["users"]["max_failures"] = 3; j["users"]["lock_s"] = 120; j["users"]["card_max_level"] = 0; });
    CHECK(c.size() == 4);
    CHECK_FALSE(access_widens(c));
    c = with([](json& j) { j["system_access"]["hold"] = "none"; j["system_access"]["hold_s"] = 5; });
    CHECK(says(c, "Hold time of that corner: 3 s -> 5 s", false));
    CHECK_FALSE(access_widens(c));

    // ---- wider: asked
    c = with([](json& j) { j["users"]["list"][0]["pin"] = "2222"; });
    CHECK(says(c, "User op: another PIN", true));
    c = with([](json& j) { j["users"]["list"][0]["card"] = "0499"; });
    CHECK(says(c, "User op: a card is added", true));
    c = with([](json& j) { j["users"]["list"][1]["card"] = "04FFFFFF"; });
    CHECK(says(c, "User admin: another card", true));
    c = with([](json& j) { j["users"]["auto_logout_s"] = 0; });
    CHECK(says(c, "Automatic logout: 300 s -> never", true));
    c = with([](json& j) { j["users"]["enabled"] = false; });
    CHECK(says(c, "User management is switched off", true));
    c = with([](json& j) { j.erase("users"); });
    CHECK(says(c, "User management is switched off", true));
    c = with([](json& j) { j["system_access"]["hold"] = "top_left"; });
    CHECK(says(c, "Corner that opens the system settings: none -> top_left", true));
    // fewer levels: everybody is level 1 then, and the system settings open from level 1
    c = with([](json& j) { j["users"]["levels"] = json::array({ "All" }); });
    CHECK(says(c, "System settings: from level 3 -> 1", true));

    // ---- a device without users: everybody may do everything already - users that come are no more than that
    json open = now;
    open.erase("users");
    c = changes(open, now);
    CHECK(says(c, "User management is switched on (2 user(s))", false));
    CHECK_FALSE(access_widens(c));
}

TEST_CASE("access: the same PIN written as a hash is the same PIN; another one is not")
{
    const json now = base();
    json hashed = now;
    hashed["users"]["list"][0].erase("pin");
    hashed["users"]["list"][0]["pin_hash"] = UserSecret::make("1111").stored();
    hashed["users"]["list"][1].erase("card");
    hashed["users"]["list"][1]["card_hash"] = UserSecret::make("card:04A1B2C3").stored();
    CHECK(changes(now, hashed).empty());
    CHECK(changes(hashed, now).empty());
    CHECK(changes(hashed, hashed).empty());
    json other = hashed;
    other["users"]["list"][0]["pin_hash"] = UserSecret::make("1112").stored();
    CHECK(says(changes(hashed, other), "User op: another PIN", true));
    CHECK(says(changes(now, other), "User op: another PIN", true));
    // (the same PIN hashed anew - another salt - cannot be told from another PIN: asked about)
    json again = hashed;
    again["users"]["list"][0]["pin_hash"] = UserSecret::make("1111").stored();
    CHECK(says(changes(hashed, again), "User op: another PIN", true));
}

TEST_CASE("access: the users set on the device (project.local.json) stay: a project's list changes nothing there, its other keys do")
{
    const json now = base();
    const json local = json::parse(R"({ "list": [ { "name": "boss", "level": 3, "pin_hash": ")" + UserSecret::make("4321").stored() + R"(" } ] })");
    // the project's list is not used on this device: adding a user to it gives nobody anything
    json evil = now;
    evil["users"]["list"].push_back({ { "name", "pwn" }, { "level", 3 }, { "pin", "0000" } });
    CHECK(changes(now, evil, &local, &local).empty());
    // ... but the level of the system settings is the project's, also there
    evil["users"]["system_level"] = 1;
    auto c = changes(now, evil, &local, &local);
    REQUIRE(c.size() == 1);
    CHECK(says(c, "System settings: from level 3 -> 1", true));
    // an install that removes the device's settings: the project's users take over - each of them is new here
    c = changes(now, now, &local, nullptr);
    CHECK(says(c, "Adds the user op (level 1)", true));
    CHECK(says(c, "Adds the user admin (level 3, with a card)", true));
    CHECK(says(c, "Removes the user boss", false));

    // from the files, as the device does it
    TempDir d;
    d.write("run/project.json", now.dump());
    d.write("run/project.local.json", json{ { "users", local } }.dump());
    const ProjectCapabilities next = project_capabilities(evil);
    c = install_access_changes((d.dir / "run" / "project.json").generic_u8string(), next);
    REQUIRE(c.size() == 1);
    CHECK(says(c, "System settings: from level 3 -> 1", true));
    c = install_access_changes((d.dir / "run" / "project.json").generic_u8string(), next, true);     // (clear_local)
    CHECK(says(c, "Adds the user pwn (level 3)", true));
    CHECK(says(c, "Removes the user boss", false));
    // no project runs yet: nothing was restricted, nothing is widened
    CHECK_FALSE(access_widens(install_access_changes((d.dir / "none" / "project.json").generic_u8string(), next)));
}

TEST_CASE("access: --capabilities shows who may operate the device, without a PIN or a card number")
{
    const ProjectCapabilities c = project_capabilities(base());
    const json j = c.to_json();
    REQUIRE(j["access"].is_array());
    const std::string all = j.dump() + c.text();
    CHECK(all.find("User admin: level 3, PIN and card") != std::string::npos);
    CHECK(all.find("User op: level 1, PIN") != std::string::npos);
    CHECK(all.find("System settings: from level 3") != std::string::npos);
    CHECK(all.find("A card alone logs in up to level 1") != std::string::npos);
    CHECK(all.find("No corner opens the system settings") != std::string::npos);
    CHECK(c.text().find("Who may operate the device") != std::string::npos);
    for(const char* secret : { "1111", "9999", "04A1B2C3" }) CHECK(all.find(secret) == std::string::npos);
    // a project without users
    const std::string none = project_capabilities(json::parse(R"({ "title": "t" })")).text();
    CHECK(none.find("No users: everybody may operate everything and open the system settings") != std::string::npos);
}

// ---------------------------------------------------------------- the tables: nothing can be forgotten

TEST_CASE("access: every key of \"users\", of a user and of \"system_access\" that --check knows is in the table, and each one widens access when it is changed that way")
{
    // what changed the wrong way gives: for each key of the table. A key that is added to the table (and with it to
    // what --check takes) and not here fails this test - it has to be decided what it means.
    const std::map<std::string, std::function<void(json&)>> widen{
        { "users.enabled", [](json& j) { j["users"]["enabled"] = false; } },
        { "users.levels", [](json& j) { j["users"]["levels"] = json::array({ "All" }); } },
        { "users.list", [](json& j) { j["users"]["list"].push_back({ { "name", "x" }, { "level", 1 }, { "pin", "0000" } }); } },
        { "users.system_level", [](json& j) { j["users"]["system_level"] = 1; } },
        { "users.card_max_level", [](json& j) { j["users"]["card_max_level"] = 3; } },
        { "users.auto_logout_s", [](json& j) { j["users"]["auto_logout_s"] = 3000; } },
        { "users.max_failures", [](json& j) { j["users"]["max_failures"] = 500; } },
        { "users.lock_s", [](json& j) { j["users"]["lock_s"] = 1; } },
        { "users.list.name", [](json& j) { j["users"]["list"][0]["name"] = "other"; } },
        { "users.list.level", [](json& j) { j["users"]["list"][0]["level"] = 3; } },
        { "users.list.pin", [](json& j) { j["users"]["list"][0]["pin"] = "0000"; } },
        { "users.list.pin_hash", [](json& j) { j["users"]["list"][0]["pin_hash"] = UserSecret::make("0000").stored(); } },
        { "users.list.card", [](json& j) { j["users"]["list"][0]["card"] = "12345"; } },
        { "users.list.card_hash", [](json& j) { j["users"]["list"][0]["card_hash"] = UserSecret::make("card:12345").stored(); } },
        { "system_access.hold", [](json& j) { j["system_access"]["hold"] = "top_right"; } },
    };
    const std::set<std::string> said_only{ "system_access.hold_s" };      // (compared and said, never a reason to ask)
    const json now = base();
    for(const AccessKeyInfo& k : access_keys()) {
        const std::string name = std::string(k.section) + "." + k.key;
        CAPTURE(name);
        CHECK(std::string(k.note).size() > 10);                     // (it says why)
        if(!k.compared || said_only.count(name)) continue;
        const auto w = widen.find(name);
        REQUIRE_MESSAGE(w != widen.end(), "a key of the table has no case here: decide what it means for who may operate the device");
        json next = now;
        w->second(next);
        CHECK(access_widens(changes(now, next)));
    }
    {
        json next = now;
        next["system_access"]["hold_s"] = 9;
        CHECK(changes(now, next).size() == 1);
    }

    // --check takes exactly the keys of the table: one it does not know is said, each of the table is taken
    TempDir d;
    auto problems = [&](const json& project) {
        d.write("p/project.json", project.dump());
        std::string all;
        for(const CheckProblem& p : check_project((d.dir / "p" / "project.json").generic_u8string())) all += p.line() + "\n";
        return all;
    };
    json odd = now;
    odd["users"]["admins"] = json::array({ "x" });
    odd["users"]["list"][0]["role"] = "admin";
    odd["system_access"]["pin"] = "1";
    const std::string p = problems(odd);
    CHECK(p.find("unknown key \"admins\"") != std::string::npos);
    CHECK(p.find("unknown key \"role\"") != std::string::npos);
    CHECK(p.find("unknown key \"pin\"") != std::string::npos);
    json all_keys = now;
    all_keys["users"]["list"][0] = { { "name", "op" }, { "level", 1 }, { "pin_hash", UserSecret::make("1111").stored() }, { "card_hash", UserSecret::make("card:777777").stored() } };
    all_keys["users"]["list"][1] = { { "name", "admin" }, { "level", 3 }, { "pin_hash", UserSecret::make("9999").stored() }, { "card_hash", UserSecret::make("card:888888").stored() } };
    CHECK(problems(all_keys).find("unknown key") == std::string::npos);
}

TEST_CASE("capabilities: every section of project.json is in the table; what reaches outward is in the fingerprint, what decides access is compared")
{
    // for each section that the table calls part of the fingerprint: a change of it that must be asked about
    const char* kWith = R"json({ "title": "t", "start_screen": "m",
        "tags": [ { "name": "a", "type": "int", "min": 0, "max": 100 }, { "name": "b", "type": "int" }, { "name": "c", "type": "int" }, { "name": "d", "type": "int" },
                  { "name": "e", "type": "int" }, { "name": "f", "type": "int" } ],
        "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "a", "area": "holding", "addr": 0 } ] } ],
        "scripts": [ { "name": "s", "trigger": "startup", "code": "tag.a = 1" } ],
        "screens": [ { "name": "m", "children": [ { "type": "button", "text": "x", "on_click": { "action": "script", "code": "tag.a = 2" } } ] } ],
        "schedules": [ { "name": "start", "at": "06:00", "do": { "action": "set", "tag": "a", "value": 1 } } ],
        "transfers": [ { "name": "t", "from": "b", "to": "a" } ],
        "simulation": { "items": [ { "tag": "b", "wave": "sine", "min": 0, "max": 1 }, { "tag": "c" }, { "tag": "d" }, { "tag": "e" }, { "tag": "f", "wave": "sine", "min": 0, "max": 1 } ] },
        "scanner": { "tag": "b", "on_scan": [ { "action": "set", "tag": "a", "value": 1 } ] },
        "mail": { "host": "smtp.example.com", "to": [ "a@example.com" ] },
        "uploads": [ { "name": "u", "url": "https://files.example.com/x/" } ],
        "remote": { "enabled": true, "port": 5900 } })json";
    const std::map<std::string, std::function<void(json&)>> change{
        { "drivers", [](json& j) { j["drivers"][0]["map"][0]["addr"] = 7; } },
        { "tags", [](json& j) { j["tags"][0]["max"] = 10000; } },
        { "scripts", [](json& j) { j["scripts"][0]["code"] = "tag.a = 99"; } },
        { "screens", [](json& j) { j["screens"][0]["children"][0]["on_click"]["code"] = "tag.a = 99"; } },
        { "schedules", [](json& j) { j["schedules"][0]["at"] = "07:00"; } },
        { "transfers", [](json& j) { j["transfers"][0]["from"] = "c"; } },
        // (the fifth simulated tag, and how far a value is moved: the line names four tags and no range)
        { "simulation", [](json& j) { j["simulation"]["items"][4]["max"] = 30000; } },
        { "scanner", [](json& j) { j["scanner"]["on_scan"][0]["value"] = 2; } },
        { "mail", [](json& j) { j["mail"]["to"][0] = "x@example.org"; } },
        { "uploads", [](json& j) { j["uploads"][0]["url"] = "https://elsewhere.example.org/"; } },
        { "remote", [](json& j) { j["remote"]["view_only"] = true; } },
    };
    const json now = json::parse(kWith);
    const std::string fp = project_capabilities(now).fingerprint();
    std::set<std::string> seen;
    for(const SectionInfo& s : project_sections()) {
        CAPTURE(s.name);
        CHECK(seen.insert(s.name).second);
        CHECK(std::string(s.note).size() > 5);
        if(s.kind == SectionKind::Access) {
            bool has = false;
            for(const AccessKeyInfo& k : access_keys()) has = has || std::string(k.section) == s.name;
            CHECK(has);
            continue;
        }
        if(s.kind != SectionKind::Fingerprint) continue;
        const auto c = change.find(s.name);
        REQUIRE_MESSAGE(c != change.end(), "a section the table calls part of the fingerprint has no case here");
        json next = now;
        c->second(next);
        CHECK(project_capabilities(next).fingerprint() != fp);
    }
    // --check takes exactly the sections of the table
    TempDir d;
    json odd = json::parse(R"({ "title": "t", "start_screen": "m", "screens": [ { "name": "m", "children": [] } ], "backdoor": { "enabled": true } })");
    d.write("p/project.json", odd.dump());
    std::string all;
    for(const CheckProblem& p : check_project((d.dir / "p" / "project.json").generic_u8string())) all += p.line() + "\n";
    CHECK(all.find("unknown key \"backdoor\"") != std::string::npos);
    for(const SectionInfo& s : project_sections()) CHECK(all.find(std::string("unknown key \"") + s.name + "\"") == std::string::npos);
}

} // TEST_SUITE
