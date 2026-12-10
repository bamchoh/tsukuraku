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
