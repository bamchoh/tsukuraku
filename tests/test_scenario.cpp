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
        { "expect": { "tag": "sp", "value": 1.5 } }, { "set": { "sp": 1 }, "wait": 10 }, { "press": "x" }, { "wait": 10, "within_ms": 100 },
        { "expect": { "tag": "sp", "value": 1, "within": 3 } }, 5 ] })json");
    for(const auto& l : p) MESSAGE(l);
    CHECK(has(p, "unknown key \"nmae\" (name, steps)"));
    CHECK(has(p, "steps[0]: set: unknown tag \"ghost\""));
    CHECK(has(p, "steps[1]: set: \"sp\": "));
    CHECK(has(p, "steps[2]: \"wait\": the time in ms"));
    CHECK(has(p, "steps[3]: expect: \"value\" is needed"));
    CHECK(has(p, "steps[4]: expect: \"sp\" never holds 1.5"));
    CHECK(has(p, "steps[5]: one of \"set\", \"wait\", \"expect\" (2 given)"));
    CHECK(has(p, "steps[6]: unknown key \"press\""));
    CHECK(has(p, "steps[7]: \"within_ms\" belongs to an \"expect\""));
    CHECK(has(p, "steps[8]: expect: unknown key \"within\""));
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
