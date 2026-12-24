// A scenario (#491, stage 2): steps run against a project without a window - `hml_runtime project.json --test
// tests/x.json`. A file of the project's tests/ folder:
//
//   { "name": "start and stop", "steps": [
//       { "set": { "line_ready": true, "temp": 25 } },          what the PLC gives (a "ro" row's tag too)
//       { "press": "start_btn" },                                the widget of that "name", at its middle, as a finger
//       { "press": "jog", "hold_ms": 500 },                      ... held that long (80 ms without)
//       { "login": "op" },                                       a user of the project, without the PIN ("": nobody)
//       { "wait": 300 },                                         ms, real time (scripts, alarms, transfers run)
//       { "expect": { "tag": "line_running", "value": true } },  now
//       { "expect": { "tag": "pos", "gt": 100, "le": 200 } },    a number: gt, ge, lt, le, ne
//       { "expect": { "screen": "main" } },                      the screen shown
//       { "expect": { "popup": "confirm" } },                    open ("": no popup is open)
//       { "expect": { "alarm": "temp_hi", "active": true } },
//       { "expect": { "tag": "speed", "value": 120 }, "within_ms": 1000 } ] }   at the latest then
//
// A press is kept from a widget as on the device: one covered there (a popup), of a "level" the user lacks, disabled,
// not shown - said, nothing is pressed. Nobody is logged in when it starts.
//
// While it runs the PLCs' tags are memory (write_tag.hpp set_write_memory): what the HMI writes goes into the tag when
// the driver - made from the project, never started - would send it; "simulation" is off, unless the scenario says "simulation": true; every PLC tag counts as read
// (its alarms are checked from the start).
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "jsonutil.hpp"

namespace hml {

class Driver;

// The PLCs of the project as memory, for one scenario: the tags know their drivers, the drivers are made (not
// started) to answer whether a write goes, no tag waits for a device. Off again when it goes.
class ScenarioMemory {
public:
    explicit ScenarioMemory(const json* drivers);
    ~ScenarioMemory();
    ScenarioMemory(const ScenarioMemory&) = delete;
    ScenarioMemory& operator=(const ScenarioMemory&) = delete;
private:
    std::vector<std::unique_ptr<Driver>> drivers_;
};

struct ScenarioResult {
    std::vector<std::string> lines;     // one a step: "ok   2 expect ..." / "FAIL 3 expect ...: it is 0"; a problem of the file
    int failed = 0;                     // steps that failed, and problems of the file
};

// What is wrong with the file itself (no steps, an unknown step, a key a step does not have ...): one line each, empty
// when it can run. Nothing runs when there is one.
std::vector<std::string> scenario_problems(const json& scenario);

// Run the steps in order; `advance(ms)` lets that much time pass with the runtime running (the main loop's work).
// A failed step is said and the steps after it still run.
ScenarioResult run_scenario(const json& scenario, const std::function<void(uint32_t ms)>& advance);

} // namespace hml
