// A scenario (scenario.hpp, #491 stage 2): the steps, the file's problems, the PLCs as memory.
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "data_transfer.hpp"
#include "project.hpp"
#include "scenario.hpp"
#include "temp_dir.hpp"
#include "write_tag.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

// a Modbus PLC (rw, ro, wo rows, write_ranges), a script that answers "start", a transfer
const char* kProject = R"json({ "start_screen": "main", "screens": [ { "name": "main", "children": [ { "type": "label", "bind": "lamp" } ] } ],
  "tags": [ { "name": "start", "type": "bool" }, { "name": "temp", "type": "float" }, { "name": "sp", "type": "int", "min": 0, "max": 100 },
            { "name": "lamp", "type": "bool" }, { "name": "t_copy", "type": "float" }, { "name": "cmd", "type": "int" }, { "name": "far", "type": "int" },
            { "name": "count", "type": "int" }, { "name": "name", "type": "string" } ],
  "drivers": [ { "type": "modbus_tcp", "host": "127.0.0.1", "write_ranges": ["holding:0-10", "coil:0-10"], "map": [
     { "tag": "start", "area": "coil", "addr": 1 }, { "tag": "temp", "area": "holding", "addr": 2, "access": "ro" },
     { "tag": "sp", "area": "holding", "addr": 3 }, { "tag": "cmd", "area": "holding", "addr": 4, "access": "wo" },
     { "tag": "far", "area": "holding", "addr": 50 } ] } ],
  "simulation": { "items": [ { "tag": "temp", "mode": "sine", "min": 0, "max": 100 } ] },
  "transfers": [ { "name": "copy", "from": "temp", "to": "t_copy", "mode": "on_change" } ],
  "scripts": [ { "name": "lamp", "trigger": "tag", "tag": "start", "code": "tag.lamp = tag.start\ntag.count = tag.count + 1" } ] })json";

// the project loaded as --test loads it: screens built, scripts and the transfer running, the PLC as memory
struct Scenario {
    Runtime rt;
    hmltest::TempDir tmp{ "hml_scenario_test" };
    std::unique_ptr<ScenarioMemory> memory;
    DriverRegistry none;
    explicit Scenario(const char* project = kProject)
    {
        std::ofstream(tmp.path() / "project.json", std::ios::binary) << project;
        REQUIRE(hml::project().load((tmp.path() / "project.json").generic_string()));
        fs::create_directories(tmp.path() / "logs");
        hml::project().start_logs(false, (tmp.path() / "logs").generic_string());   // (alarms as --test: into a folder of its own)
        memory = std::make_unique<ScenarioMemory>(hml::project().section("drivers"));
        transfers().load(hml::project().section("transfers"), nullptr, none);
        transfers().start();
        hml::project().build_screens();
        rt.advance(20);
    }
    ~Scenario()
    {
        transfers().clear();
        memory.reset();
        hml::project().stop_logs();
        hml::project().unload();
    }
    ScenarioResult run(const std::string& text)
    {
        return run_scenario(json::parse(text), [this](uint32_t ms) { rt.advance(ms ? ms : 10, 10); });
    }
    Value value(const char* tag) { return tags().find(tag)->get(); }
    WriteResult write(const char* tag, const WriteInput& in) { return write_tag(*tags().find(tag), in, { WriteFrom::Action }); }
};

bool has(const std::vector<std::string>& lines, const std::string& part)
{
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
}

std::string all(const ScenarioResult& r)
{
    std::string s;
    for(const std::string& l : r.lines) s += l + "\n";
    return s;
}

} // namespace

TEST_CASE("scenario: set, wait, expect - a step a line, a failure says what the tag holds, the steps after it still run")
{
    Scenario s;
    const ScenarioResult r = s.run(R"json({ "name": "start", "steps": [
        { "expect": { "tag": "lamp", "value": false } },
        { "set": { "start": true, "temp": 21.5 } },
        { "wait": 100 },
        { "expect": { "tag": "lamp", "value": true } },
        { "expect": { "tag": "count", "value": 5 } },
        { "expect": { "tag": "temp", "value": 21.5 } },
        { "expect": { "tag": "t_copy", "value": 21.5 }, "within_ms": 1000 } ] })json");
    MESSAGE(all(r));
    REQUIRE(r.lines.size() == 7);
    CHECK(r.lines[0] == "ok   1 expect lamp = false");
    CHECK(r.lines[1] == "ok   2 set start=true temp=21.5");
    CHECK(r.lines[2] == "ok   3 wait 100 ms");
    CHECK(r.lines[3] == "ok   4 expect lamp = true");
    CHECK(r.lines[4] == "FAIL 5 expect count = 5: it is 1");
    CHECK(r.lines[5] == "ok   6 expect temp = 21.5");
    CHECK(r.lines[6] == "ok   7 expect t_copy = 21.5 within 1000 ms");
    CHECK(r.failed == 1);
}

TEST_CASE("scenario: within_ms waits for the value at the latest that long; without it the value is looked at once")
{
    Scenario s(R"json({ "screens": [ { "name": "main", "children": [] } ], "tags": [ { "name": "go", "type": "bool" }, { "name": "done", "type": "bool" } ],
        "scripts": [ { "name": "slow", "trigger": "interval", "interval_ms": 300, "code": "if tag.go then tag.done = true end" } ] })json");
    const ScenarioResult r = s.run(R"json({ "steps": [ { "set": { "go": true } }, { "expect": { "tag": "done", "value": true } },
        { "expect": { "tag": "done", "value": true }, "within_ms": 1000 } ] })json");
    MESSAGE(all(r));
    CHECK(r.lines[1] == "FAIL 2 expect done = true: it is false");
    CHECK(r.lines[2] == "ok   3 expect done = true within 1000 ms");
}

TEST_CASE("scenario: the PLC is memory - what the HMI writes is in the tag when the driver would send it; a ro row, write_ranges, the tag's limits refuse as on the device")
{
    Scenario s;
    // a rw row: the value is there at once (as read back from the PLC)
    CHECK(s.write("sp", WriteInput::exact(Value::number(42))).ok());
    CHECK(s.value("sp").num == 42);
    // inc / dec / toggle: counted from what the tag holds
    CHECK(s.write("sp", WriteInput::add(5)).ok());
    CHECK(s.value("sp").num == 47);
    CHECK(s.write("start", WriteInput::toggle()).ok());
    CHECK(s.value("start").num == 1);
    // a wo row takes a value, not an inc (its value is not read back) - as on the device
    CHECK(s.write("cmd", WriteInput::exact(Value::number(7))).ok());
    CHECK(s.value("cmd").num == 7);
    CHECK_FALSE(s.write("cmd", WriteInput::add(1)).ok());
    // a ro row and a row outside write_ranges: the driver's own words
    const WriteResult ro = s.write("temp", WriteInput::exact(Value::number(5)));
    CHECK_FALSE(ro.ok());
    CHECK(ro.why == "'modbus_tcp' does not write it (not writable)");
    CHECK(s.value("temp").num == 0);
    const WriteResult far = s.write("far", WriteInput::exact(Value::number(5)));
    CHECK_FALSE(far.ok());
    CHECK(far.why.find("write_ranges") != std::string::npos);
    // outside the tag's limits: refused before the driver is asked
    CHECK_FALSE(s.write("sp", WriteInput::exact(Value::number(500))).ok());
    CHECK(s.value("sp").num == 47);
    // the scenario's "set" is the PLC's value: a ro row takes it
    const ScenarioResult r = s.run(R"json({ "steps": [ { "set": { "temp": 30 } }, { "expect": { "tag": "temp", "value": 30 } } ] })json");
    CHECK(r.failed == 0);
}

TEST_CASE("scenario: \"simulation\" does not run and a PLC tag does not wait for its device (its alarms are checked)")
{
    Scenario s;
    s.rt.advance(500);
    CHECK(s.value("temp").num == 0);                         // (a sine from the simulation would have moved it)
    CHECK_FALSE(tags().find("temp")->waiting_for_device());
    CHECK_FALSE(tags().find("start")->waiting_for_device());
}

TEST_CASE("scenario: what is wrong with the file is said with its place, and nothing runs")
{
    Scenario s;
    auto problems = [](const char* text) { return scenario_problems(json::parse(text)); };
    CHECK(problems(R"json({ "steps": [] })json") == std::vector<std::string>{ "\"steps\": a list of steps is needed" });
    CHECK(problems(R"json([])json") == std::vector<std::string>{ "a scenario is an object: { \"name\": ..., \"steps\": [ ... ] }" });
    const auto p = problems(R"json({ "nmae": "x", "steps": [
        { "set": { "ghost": 1 } }, { "set": { "sp": "abc" } }, { "wait": -5 }, { "expect": { "tag": "sp" } },
        { "expect": { "tag": "sp", "value": 1.5 } }, { "set": { "sp": 1 }, "wait": 10 }, { "click": "x" }, { "wait": 10, "within_ms": 100 },
        { "expect": { "tag": "sp", "value": 1, "within": 3 } }, 5 ] })json");
    for(const auto& l : p) MESSAGE(l);
    CHECK(has(p, "unknown key \"nmae\" (name, simulation, steps)"));
    CHECK(has(p, "steps[0]: set: unknown tag \"ghost\""));
    CHECK(has(p, "steps[1]: set: \"sp\": "));
    CHECK(has(p, "steps[2]: \"wait\": the time in ms"));
    CHECK(has(p, "steps[3]: expect: \"value\" (or gt, ge, lt, le, ne) is needed"));
    CHECK(has(p, "steps[4]: expect: \"sp\" never holds 1.5"));
    CHECK(has(p, "steps[5]: one of \"set\", \"press\", \"login\", \"wait\", \"expect\" (2 given)"));
    CHECK(has(p, "steps[6]: unknown key \"click\""));
    CHECK(has(p, "steps[7]: \"within_ms\" belongs to an \"expect\""));
    CHECK(has(p, "steps[8]: expect tag: unknown key \"within\""));
    CHECK(has(p, "steps[9]: a step is an object"));
    const ScenarioResult r = s.run(R"json({ "steps": [ { "set": { "sp": 9 } }, { "set": { "ghost": 1 } } ] })json");
    CHECK(r.failed == 1);
    CHECK(r.lines == std::vector<std::string>{ "FAIL steps[1]: set: unknown tag \"ghost\"" });
    CHECK(s.value("sp").num == 0);                           // (the good step did not run either)
}

TEST_CASE("scenario: a string tag and a text value; true for a bool tag is 1")
{
    Scenario s;
    const ScenarioResult r = s.run(R"json({ "steps": [ { "set": { "name": "line 1", "start": 1 } }, { "expect": { "tag": "name", "value": "line 1" } },
        { "expect": { "tag": "start", "value": true } }, { "expect": { "tag": "name", "value": "line 2" } } ] })json");
    MESSAGE(all(r));
    CHECK(r.lines[1] == "ok   2 expect name = line 1");
    CHECK(r.lines[2] == "ok   3 expect start = true");
    CHECK(r.lines[3] == "FAIL 4 expect name = line 2: it is line 1");
}

namespace {

// buttons on a screen, a popup over them, another screen, an alarm; a button of level 2 and one an "enabled" binding switches
const char* kPressProject = R"json({ "start_screen": "main",
  "users": { "list": [ { "name": "op", "level": 1, "pin": "1111" } ] },
  "tags": [ { "name": "run", "type": "bool" }, { "name": "temp", "type": "float" }, { "name": "ack", "type": "int" }, { "name": "allow", "type": "bool" },
            { "name": "held", "type": "bool" }, { "name": "pressed", "type": "int" } ],
  "alarms": { "items": [ { "name": "hot", "tag": "temp", "condition": "gt", "value": 80, "message": "hot" } ] },
  "screens": [
    { "name": "main", "children": [
      { "type": "button", "name": "go", "text": "Go", "x": 10, "y": 10, "w": 70, "h": 40, "on_click": [ { "action": "set", "tag": "run", "value": true }, { "action": "goto", "screen": "sub" } ] },
      { "type": "button", "name": "ask", "text": "Ask", "x": 10, "y": 60, "w": 70, "h": 40, "on_click": { "action": "popup", "screen": "confirm" } },
      { "type": "button", "name": "under", "text": "Under", "x": 200, "y": 110, "w": 80, "h": 40, "on_click": { "action": "set", "tag": "ack", "value": 9 } },
      { "type": "button", "name": "boss", "text": "Boss", "x": 10, "y": 110, "w": 70, "h": 40, "level": 2, "on_click": { "action": "set", "tag": "ack", "value": 50 } },
      { "type": "button", "name": "gated", "text": "Gated", "x": 10, "y": 160, "w": 70, "h": 40, "bind": { "enabled": "allow" }, "on_click": { "action": "set", "tag": "ack", "value": 60 } },
      { "type": "button", "name": "jog", "text": "Jog", "x": 100, "y": 10, "w": 70, "h": 40,
        "on_press": [ { "action": "set", "tag": "held", "value": true }, { "action": "inc", "tag": "pressed", "by": 1 } ], "on_release": { "action": "set", "tag": "held", "value": false } },
      { "type": "label", "name": "twin", "text": "a", "x": 200, "y": 10 }, { "type": "label", "name": "twin", "text": "b", "x": 200, "y": 40 } ] },
    { "name": "sub", "children": [ { "type": "button", "name": "back", "text": "Back", "on_click": { "action": "goto", "screen": "main" } } ] },
    { "name": "confirm", "popup": true, "w": 200, "h": 150, "children": [
      { "type": "button", "name": "yes", "text": "Yes", "x": 10, "y": 10, "w": 80, "h": 40, "on_click": [ { "action": "inc", "tag": "ack", "by": 1 }, { "action": "close" } ] } ] } ] })json";

} // namespace

TEST_CASE("scenario: press - at the widget's middle as a finger: an action runs, a goto changes the screen, a popup opens and closes")
{
    Scenario s(kPressProject);
    const ScenarioResult r = s.run(R"json({ "steps": [
        { "expect": { "screen": "main" } }, { "expect": { "popup": "" } },
        { "press": "ask" }, { "expect": { "popup": "confirm" } },
        { "press": "yes" }, { "expect": { "popup": "" } }, { "expect": { "tag": "ack", "value": 1 } },
        { "press": "go" }, { "expect": { "tag": "run", "value": true } }, { "expect": { "screen": "sub" } },
        { "press": "back" }, { "expect": { "screen": "main" } } ] })json");
    MESSAGE(all(r));
    CHECK(r.failed == 0);
    CHECK(r.lines[2] == "ok   3 press \"ask\"");
    CHECK(r.lines[3] == "ok   4 expect popup \"confirm\" open");
    CHECK(r.lines[5] == "ok   6 expect no popup");
    CHECK(r.lines[9] == "ok   10 expect screen \"sub\"");
}

TEST_CASE("scenario: press is kept from a widget as on the device - covered by a popup, a level the user lacks, disabled; not shown, two of a name")
{
    Scenario s(kPressProject);
    const ScenarioResult r = s.run(R"json({ "steps": [
        { "press": "boss" }, { "press": "gated" }, { "press": "twin" }, { "press": "back" },
        { "set": { "allow": true } }, { "press": "gated" }, { "expect": { "tag": "ack", "value": 60 } },
        { "press": "ask" }, { "press": "under" }, { "expect": { "tag": "ack", "value": 60 } } ] })json");
    MESSAGE(all(r));
    CHECK(r.lines[0] == "FAIL 1 press \"boss\": the user who is logged in may not operate it (its \"level\")");
    CHECK(r.lines[1] == "FAIL 2 press \"gated\": it is disabled");
    CHECK(r.lines[2] == "FAIL 3 press \"twin\": 2 widgets of that name are shown - give each its own name");
    CHECK(r.lines[3] == "FAIL 4 press \"back\": no widget of that name is shown (screen \"main\")");
    CHECK(r.lines[5] == "ok   6 press \"gated\"");
    CHECK(r.lines[6] == "ok   7 expect ack = 60");
    CHECK(r.lines[8].rfind("FAIL 9 press \"under\": the popup \"confirm\" is pressed there (at ", 0) == 0);
    CHECK(r.lines[9] == "ok   10 expect ack = 60");
    CHECK(r.failed == 5);
}

TEST_CASE("scenario: hold_ms keeps the finger down - on_press, then on_release")
{
    Scenario s(kPressProject);
    // (the press of a step ends before the next step: what it held is let go again)
    const ScenarioResult r = s.run(R"json({ "steps": [ { "press": "jog", "hold_ms": 300 }, { "expect": { "tag": "held", "value": false } },
        { "expect": { "tag": "pressed", "value": 1 } } ] })json");
    MESSAGE(all(r));
    CHECK(r.lines[0] == "ok   1 press \"jog\" for 300 ms");
    CHECK(r.failed == 0);
}

TEST_CASE("scenario: expect alarm - active or not, at once or within_ms; unknown screens, popups and alarms are mistakes of the file")
{
    Scenario s(kPressProject);
    const ScenarioResult r = s.run(R"json({ "steps": [
        { "expect": { "alarm": "hot", "active": false } },
        { "set": { "temp": 90 } }, { "expect": { "alarm": "hot", "active": true }, "within_ms": 500 },
        { "set": { "temp": 20 } }, { "expect": { "alarm": "hot", "active": true } } ] })json");
    MESSAGE(all(r));
    CHECK(r.lines[0] == "ok   1 expect alarm \"hot\" not active");
    CHECK(r.lines[2] == "ok   3 expect alarm \"hot\" active within 500 ms");
    CHECK(r.lines[4] == "FAIL 5 expect alarm \"hot\" active: it is not");
    const auto p = scenario_problems(json::parse(R"json({ "steps": [
        { "expect": { "screen": "nowhere" } }, { "expect": { "screen": "confirm" } }, { "expect": { "popup": "main" } },
        { "expect": { "alarm": "cold", "active": true } }, { "expect": { "alarm": "hot" } }, { "press": "" }, { "wait": 5, "hold_ms": 10 },
        { "expect": { "screen": "main", "value": 1 } }, { "expect": { "colour": "red" } } ] })json"));
    for(const auto& l : p) MESSAGE(l);
    CHECK(has(p, "steps[0]: expect screen: unknown screen \"nowhere\""));
    CHECK(has(p, "steps[1]: expect screen: \"confirm\" is a popup (expect popup)"));
    CHECK(has(p, "steps[2]: expect popup: \"main\" is no popup (expect screen)"));
    CHECK(has(p, "steps[3]: expect alarm: unknown alarm cold"));
    CHECK(has(p, "steps[4]: expect alarm: \"active\": true or false"));
    CHECK(has(p, "steps[5]: \"press\": the \"name\" of a widget"));
    CHECK(has(p, "steps[6]: \"hold_ms\" belongs to a \"press\""));
    CHECK(has(p, "steps[7]: expect screen: unknown key \"value\""));
    CHECK(has(p, "steps[8]: \"expect\": { \"tag\""));
}

TEST_CASE("scenario: press on an alarm banner acknowledges the alarm that has just come - no wait is needed before it")
{
    Scenario s(R"json({ "start_screen": "main", "screens": [ { "name": "main", "children": [
          { "type": "alarm_banner", "name": "band", "x": 10, "y": 10, "w": 300, "h": 60, "ack_on_tap": true } ] } ],
      "tags": [ { "name": "temp", "type": "int" } ],
      "alarms": { "items": [ { "name": "hot", "tag": "temp", "condition": "ge", "value": 90, "message": "Hot" } ] } })json");
    const ScenarioResult r = s.run(R"json({ "steps": [
        { "set": { "temp": 95 } }, { "expect": { "alarm": "hot", "active": true }, "within_ms": 1000 },
        { "press": "band" }, { "expect": { "tag": "sys.alarm.unacked", "value": 0 }, "within_ms": 1000 } ] })json");
    CHECK_MESSAGE(r.failed == 0, all(r));
}

TEST_CASE("scenario: press right after a goto waits for the change of the screen - forward, and back again")
{
    // (the two buttons at different places: what is under the finger is another widget until the new screen is there)
    Scenario s(R"json({ "start_screen": "main", "tags": [ { "name": "n", "type": "int" } ], "screens": [
        { "name": "main", "children": [ { "type": "button", "name": "go", "text": "Go", "x": 10, "y": 10, "w": 70, "h": 40, "on_click": { "action": "goto", "screen": "sub" } },
                                        { "type": "button", "name": "one", "text": "1", "x": 200, "y": 100, "w": 70, "h": 40, "on_click": { "action": "inc", "tag": "n", "by": 1 } } ] },
        { "name": "sub", "children": [ { "type": "button", "name": "ten", "text": "10", "x": 100, "y": 60, "w": 70, "h": 40, "on_click": { "action": "inc", "tag": "n", "by": 10 } },
                                       { "type": "button", "name": "back", "text": "Back", "x": 10, "y": 150, "w": 70, "h": 40, "on_click": { "action": "goto", "screen": "main", "anim": "slide_left" } } ] } ] })json");
    const ScenarioResult r = s.run(R"json({ "steps": [
        { "press": "go" }, { "expect": { "screen": "sub" } }, { "press": "ten" }, { "expect": { "tag": "n", "value": 10 } },
        { "press": "back" }, { "expect": { "screen": "main" } }, { "press": "one" }, { "expect": { "tag": "n", "value": 11 } },
        { "press": "go" }, { "press": "ten" }, { "expect": { "tag": "n", "value": 21 } } ] })json");
    CHECK_MESSAGE(r.failed == 0, all(r));
}

TEST_CASE("goto: a script that goes back as the screen opens - the screen drawn is the one the runtime says")
{
    Scenario s(R"json({ "start_screen": "main", "tags": [ { "name": "n", "type": "int" } ], "screens": [
        { "name": "main", "children": [ { "type": "label", "name": "m", "text": "main" } ] }, { "name": "sub", "children": [ { "type": "label", "name": "s", "text": "sub" } ] } ],
        "scripts": [ { "name": "guard", "trigger": "screen_show", "screen": "sub", "code": "goto_screen('main')" } ] })json");
    s.rt.advance(400);
    lv_obj_t* const main_obj = lv_screen_active();
    REQUIRE(ui().show_screen("sub", "fade"));
    s.rt.advance(600);
    REQUIRE(ui().current_screen().value_or("") == "main");
    CHECK(lv_screen_active() == main_obj);
    // ... and by "back", in the same pass
    REQUIRE(ui().add_screen(json::parse(R"json({ "name": "third", "children": [] })json"), ""));
    REQUIRE(ui().show_screen("third", "fade"));
    REQUIRE(ui().back());
    s.rt.advance(600);
    REQUIRE(ui().current_screen().value_or("") == "main");
    CHECK(lv_screen_active() == main_obj);
}

TEST_CASE("alarm list: a tap on a row runs the list's on_click - but not the tap that acknowledges")
{
    const std::string project = R"json({ "start_screen": "main", "tags": [ { "name": "temp", "type": "int" } ],
      "alarms": { "items": [ { "name": "hot", "tag": "temp", "condition": "ge", "value": 90, "message": "Hot" } ] }, "screens": [
        { "name": "main", "children": [ { "type": "alarm_list", "name": "list", "x": 10, "y": 10, "w": 300, "h": 56, "row_height": 48, LIST "on_click": { "action": "goto", "screen": "sub" } } ] },
        { "name": "sub", "children": [ { "type": "button", "name": "back", "text": "Back", "x": 10, "y": 100, "w": 70, "h": 40, "on_click": { "action": "goto", "screen": "main" } } ] } ] })json";
    auto with = [&](const std::string& list) { std::string p = project; return p.replace(p.find("LIST"), 4, list); };
    const std::string alarm = R"json({ "set": { "temp": 95 } }, { "expect": { "alarm": "hot", "active": true }, "within_ms": 1000 }, { "wait": 400 },)json";
    {   // a list that only shows: the row opens the screen, and nothing is acknowledged
        Scenario s(with(R"json("ack_on_tap": false,)json").c_str());
        const ScenarioResult r = s.run("{ \"steps\": [" + alarm + R"json(
            { "press": "list" }, { "expect": { "screen": "sub" } }, { "expect": { "tag": "sys.alarm.unacked", "value": 1 } } ] })json");
        CHECK_MESSAGE(r.failed == 0, all(r));
    }
    {   // the tap that acknowledges stays there; the next one, with nothing to acknowledge, opens the screen
        Scenario s(with("").c_str());
        const ScenarioResult r = s.run("{ \"steps\": [" + alarm + R"json(
            { "press": "list" }, { "expect": { "tag": "sys.alarm.unacked", "value": 0 } }, { "expect": { "screen": "main" } }, { "wait": 400 },
            { "press": "list" }, { "expect": { "screen": "sub" } } ] })json");
        CHECK_MESSAGE(r.failed == 0, all(r));
    }
}

TEST_CASE("scenario: login - a user of the project without the PIN, \"\" for nobody; what the level allows follows")
{
    const char* project = R"json({ "start_screen": "main", "tags": [ { "name": "n", "type": "int" } ],
      "users": { "list": [ { "name": "op", "level": 1, "pin": "1111" }, { "name": "boss", "level": 2, "pin": "2222" } ] }, "screens": [
        { "name": "main", "children": [ { "type": "button", "name": "go", "text": "Go", "x": 10, "y": 10, "w": 70, "h": 40, "level": 2, "on_click": { "action": "set", "tag": "n", "value": 5 } },
                                        { "type": "button", "name": "to_set", "text": "Set", "x": 10, "y": 60, "w": 70, "h": 40, "on_click": { "action": "goto", "screen": "settings" } } ] },
        { "name": "settings", "level": 2, "children": [ { "type": "label", "text": "x" } ] } ] })json";
    Scenario s(project);
    const ScenarioResult r = s.run(R"json({ "steps": [
        { "login": "op" }, { "press": "go" },
        { "login": "boss" }, { "expect": { "tag": "sys.user.level", "value": 2 } }, { "press": "go" }, { "expect": { "tag": "n", "value": 5 } },
        { "login": "" }, { "expect": { "tag": "sys.user.logged_in", "value": false } }, { "press": "go" },
        { "press": "to_set" }, { "wait": 300 }, { "login": "boss" }, { "wait": 300 }, { "expect": { "screen": "settings" } } ] })json");
    REQUIRE_MESSAGE(r.lines.size() == 14, all(r));
    CHECK_MESSAGE(r.failed == 2, all(r));
    CHECK(r.lines[0] == "ok   1 login \"op\"");
    CHECK(r.lines[1].rfind("FAIL 2 press \"go\": the user", 0) == 0);
    CHECK(r.lines[6] == "ok   7 login: nobody");
    CHECK(r.lines[8].rfind("FAIL 9 press \"go\": the user", 0) == 0);
    const ScenarioResult bad = s.run(R"json({ "steps": [ { "login": "nobody" }, { "login": 1 } ] })json");
    CHECK_MESSAGE(has(bad.lines, "steps[0]: \"login\": no user \"nobody\" (op, boss)"), all(bad));
    CHECK_MESSAGE(has(bad.lines, "steps[1]: \"login\": the name of a user (\"\": nobody)"), all(bad));
}

TEST_CASE("scenario: expect compares - gt, ge, lt, le, ne; the line says the value; a number only, not beside \"value\"")
{
    Scenario s(R"json({ "start_screen": "main", "tags": [ { "name": "pos", "type": "float", "min": 0, "max": 500 }, { "name": "t", "type": "string" } ],
        "screens": [ { "name": "main", "children": [] } ] })json");
    const ScenarioResult r = s.run(R"json({ "steps": [ { "set": { "pos": 120.5 } },
        { "expect": { "tag": "pos", "gt": 100 } }, { "expect": { "tag": "pos", "ge": 120.5, "lt": 121 } }, { "expect": { "tag": "pos", "le": 120 } },
        { "expect": { "tag": "pos", "ne": 120.5 } }, { "expect": { "tag": "pos", "lt": 120.5 } } ] })json");
    REQUIRE_MESSAGE(r.lines.size() == 6, all(r));
    CHECK(r.lines[1] == "ok   2 expect pos gt 100: it is 120.5");
    CHECK(r.lines[2] == "ok   3 expect pos ge 120.5 lt 121: it is 120.5");
    CHECK(r.lines[3] == "FAIL 4 expect pos le 120: it is 120.5");
    CHECK(r.lines[4] == "FAIL 5 expect pos ne 120.5: it is 120.5");
    CHECK(r.lines[5] == "FAIL 6 expect pos lt 120.5: it is 120.5");
    const ScenarioResult bad = s.run(R"json({ "steps": [ { "expect": { "tag": "pos", "gt": "a" } }, { "expect": { "tag": "t", "gt": 1 } },
        { "expect": { "tag": "pos", "gt": 1, "value": 2 } }, { "expect": { "tag": "pos" } } ] })json");
    CHECK_MESSAGE(has(bad.lines, "steps[0]: expect: \"gt\": a number"), all(bad));
    CHECK_MESSAGE(has(bad.lines, "steps[1]: expect: \"t\" holds a text: compare it with \"value\""), all(bad));
    CHECK_MESSAGE(has(bad.lines, "steps[2]: expect: \"value\" or a comparison (gt, ge, lt, le, ne), not both"), all(bad));
    CHECK_MESSAGE(bad.failed == 4, all(bad));
}

TEST_CASE("scenario: \"simulation\": true - the project's simulation moves its values while the steps run; off without it")
{
    const char* project = R"json({ "start_screen": "main", "tags": [ { "name": "run", "type": "bool" }, { "name": "level", "type": "float", "min": 0, "max": 100 } ],
        "simulation": { "items": [ { "tag": "level", "mode": "follow", "target": 100, "rate": 200, "when": "run", "idle": 0 } ] },
        "screens": [ { "name": "main", "children": [] } ] })json";
    const std::string steps = R"json("steps": [ { "set": { "run": true } }, { "expect": { "tag": "level", "gt": 0.5 }, "within_ms": 3000 }, { "expect": { "tag": "sys.sim.active", "value": true } } ] })json";
    {
        Scenario s(project);
        const ScenarioResult on = s.run("{ \"simulation\": true, " + steps);
        CHECK_MESSAGE(on.failed == 0, all(on));
        const double after = s.value("level").as_number();
        s.rt.advance(300, 10);
        CHECK(s.value("level").as_number() == after);                 // (it ends with the scenario)
    }
    {
        Scenario s(project);
        const ScenarioResult off = s.run("{ " + steps);
        CHECK_MESSAGE(off.failed == 1, all(off));
        CHECK_MESSAGE(has(s.run("{ \"simulation\": 1, " + steps).lines, "\"simulation\": true or false"), "a number");
    }
    Scenario none(R"json({ "start_screen": "main", "tags": [ { "name": "run", "type": "bool" }, { "name": "level", "type": "float" } ], "screens": [ { "name": "main", "children": [] } ] })json");
    CHECK(has(none.run("{ \"simulation\": true, " + steps).lines, "\"simulation\": the project has no \"simulation\" that is on"));
}
