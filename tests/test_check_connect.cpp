// hml_runtime --check: how the parts of a project are connected (check_connect.cpp, issue #491 stage 1). All advice.
#include <doctest.h>
#include "check.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace hml;
namespace fs = std::filesystem;

namespace {

struct Proj {
    hmltest::TempDir tmp{ "hml_check_connect_test" };
    fs::path dir = tmp.path();
    Proj() { fs::create_directories(dir / "screens"); }
    void write(const std::string& rel, const std::string& text)
    {
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
    }
    // the advice; the check itself must pass
    std::vector<std::string> advice()
    {
        std::vector<CheckProblem> a;
        const auto problems = check_project((dir / "project.json").generic_string(), nullptr, nullptr, &a);
        for(const CheckProblem& x : problems) MESSAGE(x.line());
        CHECK(problems.empty());
        std::vector<std::string> out;
        for(const CheckProblem& x : a) out.push_back(x.line());
        return out;
    }
};

bool has(const std::vector<std::string>& lines, const std::string& part)
{
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
}

} // namespace

TEST_CASE("check connect: a button that does nothing; a checkable bound button and a button with an action are fine")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "run", "type": "bool" } ],
        "simulation": { "items": [ { "tag": "run", "mode": "square" } ] }, "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "name": "idle", "text": "Start" },
        { "type": "button", "text": "Run", "checkable": true, "bind": { "checked": "run" } },
        { "type": "button", "text": "Stop", "on_click": { "action": "set", "tag": "run", "value": false } } ] })json");
    const auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(has(a, "children[0] (button): button \"idle\": pressing it does nothing"));
    CHECK(!has(a, "children[1]"));
    CHECK(!has(a, "children[2]"));
}

TEST_CASE("check connect: a tag that is shown and that nothing gives a value; a fixed starting value, a simulation, an action give one")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a",
        "tags": [ { "name": "lost", "type": "int" }, { "name": "zero", "type": "int", "init": 0 }, { "name": "limit", "type": "int", "init": 80 },
                  { "name": "simd", "type": "int" }, { "name": "setp", "type": "int" } ],
        "simulation": { "items": [ { "tag": "simd", "mode": "sine" } ] },
        "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "label", "bind": "lost" }, { "type": "label", "bind": "zero" }, { "type": "label", "bind": "limit" },
        { "type": "label", "bind": "simd" }, { "type": "label", "bind": "setp" },
        { "type": "button", "text": "+", "on_click": { "action": "inc", "tag": "setp", "by": 1 } } ] })json");
    const auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(has(a, "tag \"lost\": it is shown (or used by an alarm), but nothing gives it a value"));
    CHECK(has(a, "tag \"zero\": it is shown"));                   // 0 is no value anyone chose
    CHECK(!has(a, "tag \"limit\""));
    CHECK(!has(a, "tag \"simd\""));
    CHECK(!has(a, "tag \"setp\""));
}

TEST_CASE("check connect: a tag that is written and that nothing uses")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "orphan", "type": "bool" }, { "name": "go", "type": "bool" } ],
        "simulation": { "items": [ { "tag": "go", "mode": "square" } ] }, "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "text": "A", "on_click": { "action": "set", "tag": "orphan", "value": true } },
        { "type": "button", "text": "B", "on_click": { "action": "set", "tag": "go", "value": true } } ] })json");
    const auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(has(a, "tag \"orphan\": it is written, but nothing uses it"));
    CHECK(!has(a, "tag \"go\""));
}

TEST_CASE("check connect: a screen that nothing opens; the start screen, a goto, a popup and a script open theirs")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [],
        "scripts": [ { "name": "s", "trigger": "startup", "code": "if false then goto_screen(\"d\") end" } ],
        "screens": [ "screens/a.json", "screens/b.json", "screens/c.json", "screens/d.json", "screens/lone.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "text": "B", "on_click": { "action": "goto", "screen": "b" } },
        { "type": "button", "text": "C", "on_click": { "action": "popup", "screen": "c" } } ] })json");
    p.write("screens/b.json", R"json({ "name": "b", "children": [ { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
    p.write("screens/c.json", R"json({ "name": "c", "popup": true, "children": [ { "type": "button", "text": "x", "on_click": { "action": "close" } } ] })json");
    p.write("screens/d.json", R"json({ "name": "d", "children": [ { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
    p.write("screens/lone.json", R"json({ "name": "lone", "children": [ { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
    const auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(has(a, "screen \"lone\": nothing opens it"));
    CHECK(!has(a, "screen \"a\": nothing"));
    CHECK(!has(a, "screen \"b\": nothing"));
    CHECK(!has(a, "screen \"c\": nothing"));
    CHECK(!has(a, "screen \"d\": nothing"));
}

TEST_CASE("check connect: a script that builds a tag or screen name - what it may name is not advised on (no advice that may be wrong)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a",
        "tags": [ { "name": "m1_state", "type": "int" }, { "name": "m2_state", "type": "int" }, { "name": "lost", "type": "int" } ],
        "scripts": [ { "name": "s", "trigger": "interval", "interval_ms": 200,
                       "code": [ "for i = 1, 2 do tag[\"m\" .. i .. \"_state\"] = i end", "if false then goto_screen(\"page\" .. 2) end" ] } ],
        "screens": [ "screens/a.json", "screens/page2.json", "screens/lone.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "label", "bind": "m1_state" }, { "type": "label", "bind": "m2_state" }, { "type": "label", "bind": "lost" } ] })json");
    p.write("screens/page2.json", R"json({ "name": "page2", "children": [ { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
    p.write("screens/lone.json", R"json({ "name": "lone", "children": [ { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
    auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(!has(a, "m1_state"));
    CHECK(!has(a, "m2_state"));
    CHECK(has(a, "tag \"lost\": it is shown"));
    CHECK(!has(a, "screen \"page2\""));
    CHECK(has(a, "screen \"lone\": nothing opens it"));

    // tag[name], a name with no text in quotes: any tag may be meant - no tag advice at all
    p.write("project.json", R"json({ "start_screen": "a",
        "tags": [ { "name": "m1_state", "type": "int" }, { "name": "m2_state", "type": "int" }, { "name": "lost", "type": "int" } ],
        "scripts": [ { "name": "s", "trigger": "interval", "interval_ms": 200, "code": "local n = 'x' tag[n] = 1" } ],
        "screens": [ "screens/a.json", "screens/page2.json", "screens/lone.json" ] })json");
    a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(!has(a, "tag \""));
    CHECK(has(a, "screen \"page2\": nothing opens it"));
}

TEST_CASE("check connect: the bundled sample projects get no connection advice")
{
    for(const auto& e : fs::directory_iterator(fs::path(HML_TEST_SOURCE_DIR) / "projects")) {
        const fs::path pj = e.path() / "project.json";
        if(!fs::exists(pj)) continue;
        std::vector<CheckProblem> a;
        check_project(pj.generic_string(), nullptr, nullptr, &a);
        for(const CheckProblem& x : a) {
            const std::string l = x.line();
            const bool conn = l.find("pressing it does nothing") != std::string::npos || l.find("nothing gives it a value") != std::string::npos ||
                              l.find("nothing uses it") != std::string::npos || l.find("nothing opens it") != std::string::npos;
            const std::string where = pj.generic_string() + ": " + l;
            CHECK_MESSAGE(!conn, where);
        }
    }
}

// ---------------------------------------------------------------- "equipment" (#491 stage 3)

namespace {

std::vector<std::string> lines(const std::vector<CheckProblem>& v)
{
    std::vector<std::string> out;
    for(const CheckProblem& x : v) out.push_back(x.line());
    return out;
}

// the project of the equipment tests: pump1 is shown on "a" (its running tag) and has an alarm on its fault tag
const char* kEquipTags = R"json("tags": [ { "name": "P1_RUN", "type": "bool" }, { "name": "P1_FLT", "type": "bool" }, { "name": "P1_OVL", "type": "bool" },
    { "name": "P1_SPD", "type": "float" }, { "name": "P2_RUN", "type": "bool" } ],
    "simulation": { "items": [ { "tag": "P1_RUN", "mode": "square" }, { "tag": "P1_FLT", "mode": "square" }, { "tag": "P1_OVL", "mode": "square" },
                               { "tag": "P1_SPD", "mode": "sine" }, { "tag": "P2_RUN", "mode": "square" } ] },
    "alarms": { "items": [ { "name": "p1_flt", "tag": "P1_FLT", "message": "Pump 1 fault", "equipment": "Pump 1" } ] })json";

void equip_screens(Proj& p)
{
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "led", "bind": { "on": "P1_RUN" } }, { "type": "label", "bind": { "text": "P1_SPD" } }, { "type": "led", "bind": { "on": "P2_RUN" } },
        { "type": "button", "text": "B", "on_click": { "action": "goto", "screen": "b" } } ] })json");
    p.write("screens/b.json", R"json({ "name": "b", "children": [
        { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
}

} // namespace

TEST_CASE("check equipment: none is as before; a valid one - one fault, a list of faults, a role of its own, no name, no screens - is no problem")
{
    Proj p;
    equip_screens(p);
    p.write("project.json", std::string(R"json({ "start_screen": "a", )json") + kEquipTags + R"json(,
        "alarms": { "items": [ { "name": "f", "tag": "P1_FLT", "message": "x" }, { "name": "o", "tag": "P1_OVL", "message": "y" } ] },
        "equipment": [ { "id": "pump1", "name": "Pump 1", "screens": [ "a" ], "tags": { "running": "P1_RUN", "fault": [ "P1_FLT", "P1_OVL" ], "speed": "P1_SPD" } },
                       { "id": "pump2", "tags": { "running": "P2_RUN" } } ],
        "screens": [ "screens/a.json", "screens/b.json" ] })json");
    const auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(!has(a, "equipment"));
}

TEST_CASE("check equipment: what cannot be is a problem")
{
    Proj p;
    equip_screens(p);
    p.write("project.json", std::string(R"json({ "start_screen": "a", )json") + kEquipTags + R"json(,
        "equipment": [ { "name": "no id" }, { "id": "" }, { "id": "pump1" }, { "id": "pump1" }, { "id": "pump 3" },
                       { "id": "p4", "tags": { "running": "NOPE", "fault": [ "P1_FLT", "GONE" ], "speed": 5 } },
                       { "id": "p5", "screens": [ "a", "zz" ], "tags": [ "P1_RUN" ] },
                       { "id": "p6", "screens": "a", "tags": { "fault": 1 }, "name": 3, "colour": "red" }, 7 ],
        "screens": [ "screens/a.json", "screens/b.json" ] })json");
    std::vector<CheckProblem> adv;
    const auto pr = lines(check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &adv));
    for(const auto& l : pr) MESSAGE(l);
    CHECK(has(pr, "equipment[0]: no \"id\""));
    CHECK(has(pr, "equipment[1]: no \"id\""));
    CHECK(has(pr, "equipment[3] (pump1): id \"pump1\" is also the id of equipment[2]"));
    CHECK(!has(pr, "equipment[2] (pump1)"));
    CHECK(has(pr, "equipment[4] (pump 3): id \"pump 3\": letters, digits and _ only"));
    CHECK(has(pr, "equipment[5] (p4): tags: running: unknown tag \"NOPE\""));
    CHECK(has(pr, "equipment[5] (p4): tags: fault: unknown tag \"GONE\""));
    CHECK(!has(pr, "\"P1_FLT\""));
    CHECK(has(pr, "equipment[5] (p4): tags: speed: a tag name"));
    CHECK(has(pr, "equipment[6] (p5): screens: unknown screen \"zz\""));
    CHECK(has(pr, "equipment[6] (p5): \"tags\" is an object"));
    CHECK(has(pr, "equipment[7] (p6): \"screens\" is a list of screen names"));
    CHECK(has(pr, "equipment[7] (p6): tags: fault: a tag name or a list of tag names"));
    CHECK(has(pr, "equipment[7] (p6): \"name\" is a text"));
    CHECK(has(pr, "equipment[7] (p6): unknown key \"colour\""));
    CHECK(has(pr, "equipment[8]: an object"));

    p.write("project.json", std::string(R"json({ "start_screen": "a", )json") + kEquipTags + R"json(, "equipment": { "id": "x" },
        "screens": [ "screens/a.json", "screens/b.json" ] })json");
    CHECK(has(lines(check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, nullptr)), "equipment: a list of"));
}

TEST_CASE("check equipment: advice - a tag no screen shows, a screen without its running tag, a fault no alarm watches")
{
    Proj p;
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "led", "bind": { "on": "P1_RUN" } },
        { "type": "button", "text": "B", "on_click": { "action": "goto", "screen": "b" } } ] })json");
    p.write("screens/b.json", R"json({ "name": "b", "children": [
        { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
    p.write("project.json", std::string(R"json({ "start_screen": "a", )json") + kEquipTags + R"json(,
        "equipment": [ { "id": "pump1", "screens": [ "a", "b" ], "tags": { "running": "P1_RUN", "fault": [ "P1_FLT", "P1_OVL" ], "speed": "P1_SPD" } } ],
        "screens": [ "screens/a.json", "screens/b.json" ] })json");
    const auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(has(a, "equipment \"pump1\": tag \"P1_SPD\" (speed) is shown on no screen"));
    CHECK(!has(a, "tag \"P1_RUN\" (running) is shown on no screen"));
    CHECK(has(a, "equipment \"pump1\": screen \"b\" does not show its running tag \"P1_RUN\""));
    CHECK(!has(a, "screen \"a\" does not show"));
    CHECK(has(a, "equipment \"pump1\": no alarm watches its fault tag \"P1_OVL\""));
    CHECK(!has(a, "fault tag \"P1_FLT\""));                       // an alarm watches it ...
    CHECK(!has(a, "tag \"P1_FLT\" (fault) is shown on no screen"));  // ... and shows it
    CHECK(has(a, "tag \"P1_OVL\" (fault) is shown on no screen"));
}

TEST_CASE("check equipment: a template shows its tags on the screens made on it; a script that names a tag may show it")
{
    Proj p;
    p.write("screens/frame.json", R"json({ "name": "frame", "children": [ { "type": "led", "bind": { "on": "P1_RUN" } },
        { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } }, { "type": "button", "text": "B", "on_click": { "action": "goto", "screen": "b" } } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "template": "frame" })json");
    p.write("screens/b.json", R"json({ "name": "b", "children": [ { "type": "label", "name": "spd" } ] })json");
    p.write("project.json", std::string(R"json({ "start_screen": "a", )json") + kEquipTags + R"json(,
        "scripts": [ { "name": "s", "trigger": "interval", "interval_ms": 500, "code": "set_text('spd', tostring(tag.P1_SPD))" } ],
        "equipment": [ { "id": "pump1", "screens": [ "a" ], "tags": { "running": "P1_RUN", "speed": "P1_SPD" } } ],
        "screens": [ "screens/frame.json", "screens/a.json", "screens/b.json" ] })json");
    const auto a = p.advice();
    for(const auto& l : a) MESSAGE(l);
    CHECK(!has(a, "equipment \"pump1\""));
}

TEST_CASE("check equipment: the advice of stage 1 is the same with the equipment and without it")
{
    Proj p;
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "text": "x", "on_click": { "action": "set", "tag": "orphan", "value": true } }, { "type": "label", "bind": "lost" } ] })json");
    p.write("screens/lone.json", R"json({ "name": "lone", "children": [ { "type": "button", "text": "A", "on_click": { "action": "goto", "screen": "a" } } ] })json");
    const std::string head = R"json({ "start_screen": "a", "tags": [ { "name": "orphan", "type": "bool" }, { "name": "lost", "type": "int" } ],
        "screens": [ "screens/a.json", "screens/lone.json" ])json";
    p.write("project.json", head + " }");
    const auto before = p.advice();
    p.write("project.json", head + R"json(, "equipment": [ { "id": "m", "screens": [ "lone" ], "tags": { "cmd": "orphan", "value": "lost" } } ] })json");
    std::vector<std::string> after;
    for(const auto& l : p.advice()) if(l.find("equipment") == std::string::npos) after.push_back(l);
    for(const auto& l : after) MESSAGE(l);
    CHECK(has(before, "tag \"orphan\": it is written, but nothing uses it"));
    CHECK(has(before, "tag \"lost\": it is shown"));
    CHECK(has(before, "screen \"lone\": nothing opens it"));
    CHECK(after == before);
}
