// A scenario: steps run against a project without a window (scenario.hpp, #491 stage 2).
#include "scenario.hpp"
#include <algorithm>
#include <cmath>
#include "driver.hpp"
#include "project.hpp"
#include "tag.hpp"
#include "util.hpp"
#include "write_tag.hpp"

namespace hml {

// ================================================================ the PLCs as memory

ScenarioMemory::ScenarioMemory(const json* drivers)
{
    mark_device_drivers(drivers);                         // (each tag knows its driver: a write of it asks that one)
    DriverRegistry reg;
    reg.register_builtins();
    drivers_ = reg.make_unstarted(drivers);
    std::vector<const Driver*> made;
    for(const auto& d : drivers_) made.push_back(d.get());
    set_write_memory([made](const std::string& name) -> const Driver* {
        for(const Driver* d : made) if(d->name() == name) return d;
        return nullptr;
    });
    // every PLC tag counts as read: its alarms are checked from the start (Project::start_logs marked them waiting)
    for(Tag* t : tags().all()) t->set_device_fed(false);
}

ScenarioMemory::~ScenarioMemory()
{
    set_write_memory(nullptr);
    mark_device_drivers(nullptr);
}

// ================================================================ the file

namespace {

constexpr uint32_t kMaxWaitMs = 600000;                  // (a step waits at most ten minutes)

// a value of the file as the text a tag reads (Tag::from_text): true / false, a number, a text
std::string value_text(const json& v)
{
    if(v.is_boolean()) return v.get<bool>() ? "true" : "false";
    if(v.is_number()) return number_text(v.get<double>());
    if(v.is_string()) return v.get<std::string>();
    return json_text(v);
}

bool plain_value(const json& v) { return v.is_boolean() || v.is_number() || v.is_string(); }

bool wait_ms(const json& v) { return v.is_number() && v.get<double>() >= 0 && v.get<double>() <= kMaxWaitMs; }

std::string step_name(size_t i) { return "steps[" + std::to_string(i) + "]"; }

// the value the tag would hold for `want` (a number fitted to its type: true is 1), or why it cannot hold it
std::optional<Value> wanted(const Tag& t, const json& want, std::string* why)
{
    ValueFit fit = ValueFit::Ok;
    auto v = t.from_text(value_text(want), &fit, why);
    return v;
}

bool same(const Tag& t, const Value& have, const Value& want)
{
    if(t.type() == TagType::String) return have.str == want.str;
    const double a = have.num, b = want.num;
    return a == b || std::fabs(a - b) <= 1e-9 * std::max(1.0, std::fabs(b));
}

} // namespace

std::vector<std::string> scenario_problems(const json& scenario)
{
    std::vector<std::string> out;
    if(!scenario.is_object()) { out.push_back("a scenario is an object: { \"name\": ..., \"steps\": [ ... ] }"); return out; }
    for(auto it = scenario.begin(); it != scenario.end(); ++it)
        if(it.key() != "name" && it.key() != "steps" && it.key().rfind('_', 0) != 0) out.push_back("unknown key \"" + it.key() + "\" (name, steps)");
    const json* steps = jget(scenario, "steps");
    if(!steps || !steps->is_array() || steps->empty()) { out.push_back("\"steps\": a list of steps is needed"); return out; }
    for(size_t i = 0; i < steps->size(); i++) {
        const json& s = (*steps)[i];
        const std::string at = step_name(i);
        if(!s.is_object()) { out.push_back(at + ": a step is an object ({ \"set\": ... }, { \"wait\": ... }, { \"expect\": ... })"); continue; }
        int kinds = 0;
        for(auto it = s.begin(); it != s.end(); ++it) {
            const std::string& k = it.key();
            if(k == "set" || k == "wait" || k == "expect") kinds++;
            else if(k == "within_ms") { if(!s.contains("expect")) out.push_back(at + ": \"within_ms\" belongs to an \"expect\""); }
            else if(k.rfind('_', 0) != 0) out.push_back(at + ": unknown key \"" + k + "\" (set, wait, expect, within_ms)");
        }
        if(kinds != 1) { out.push_back(at + ": one of \"set\", \"wait\", \"expect\" (" + std::to_string(kinds) + " given)"); continue; }
        if(const json* set = jget(s, "set")) {
            if(!set->is_object() || set->empty()) out.push_back(at + ": \"set\": { \"<tag>\": <value>, ... }");
            else for(auto it = set->begin(); it != set->end(); ++it) {
                const Tag* t = tags().find(it.key());
                std::string why;
                if(!t) out.push_back(at + ": set: unknown tag \"" + it.key() + "\"");
                else if(!plain_value(it.value())) out.push_back(at + ": set: \"" + it.key() + "\": a value is true / false, a number or a text");
                else if(!wanted(*t, it.value(), &why)) out.push_back(at + ": set: \"" + it.key() + "\": " + why);
            }
        }
        if(const json* w = jget(s, "wait"); w && !wait_ms(*w)) out.push_back(at + ": \"wait\": the time in ms, 0 .. " + std::to_string(kMaxWaitMs));
        if(const json* w = jget(s, "within_ms"); w && !wait_ms(*w)) out.push_back(at + ": \"within_ms\": the time in ms, 0 .. " + std::to_string(kMaxWaitMs));
        if(const json* e = jget(s, "expect")) {
            if(!e->is_object()) { out.push_back(at + ": \"expect\": { \"tag\": \"<tag>\", \"value\": <value> }"); continue; }
            for(auto it = e->begin(); it != e->end(); ++it)
                if(it.key() != "tag" && it.key() != "value") out.push_back(at + ": expect: unknown key \"" + it.key() + "\" (tag, value)");
            const std::string tag = jstr(*e, "tag", "");
            const json* value = jget(*e, "value");
            const Tag* t = tags().find(tag);
            std::string why;
            if(tag.empty()) out.push_back(at + ": expect: \"tag\" is needed");
            else if(!t) out.push_back(at + ": expect: unknown tag \"" + tag + "\"");
            if(!value) out.push_back(at + ": expect: \"value\" is needed");
            else if(!plain_value(*value)) out.push_back(at + ": expect: \"value\" is true / false, a number or a text");
            else if(t && !wanted(*t, *value, &why)) out.push_back(at + ": expect: \"" + tag + "\" never holds " + value_text(*value) + ": " + why);
        }
    }
    return out;
}

ScenarioResult run_scenario(const json& scenario, const std::function<void(uint32_t ms)>& advance)
{
    ScenarioResult r;
    const std::vector<std::string> problems = scenario_problems(scenario);
    if(!problems.empty()) {
        for(const std::string& p : problems) r.lines.push_back("FAIL " + p);
        r.failed = static_cast<int>(problems.size());
        return r;
    }
    const json& steps = scenario["steps"];
    for(size_t i = 0; i < steps.size(); i++) {
        const json& s = steps[i];
        const std::string n = std::to_string(i + 1);
        auto pass = [&](const std::string& what) { r.lines.push_back("ok   " + n + " " + what); };
        auto fail = [&](const std::string& what) { r.lines.push_back("FAIL " + n + " " + what); r.failed++; };
        if(const json* set = jget(s, "set")) {
            // what the PLC gives: into the tag as a read of the device would put it - not a write of the HMI
            std::string what = "set";
            for(auto it = set->begin(); it != set->end(); ++it) {
                Tag* t = tags().find(it.key());
                if(auto v = wanted(*t, it.value(), nullptr)) t->set(*v, nullptr);
                what += " " + it.key() + "=" + value_text(it.value());
            }
            advance(0);                                   // (what follows from it - bindings, scripts on a change - now)
            pass(what);
        }
        else if(const json* w = jget(s, "wait")) {
            const uint32_t ms = static_cast<uint32_t>(w->get<double>());
            advance(ms);
            pass("wait " + std::to_string(ms) + " ms");
        }
        else if(const json* e = jget(s, "expect")) {
            const std::string tag = jstr(*e, "tag", "");
            const Tag* t = tags().find(tag);
            const Value want = *wanted(*t, (*e)["value"], nullptr);
            const uint32_t within = jget(s, "within_ms") ? static_cast<uint32_t>(s["within_ms"].get<double>()) : 0;
            const std::string what = "expect " + tag + " = " + want.format() + (within ? " within " + std::to_string(within) + " ms" : "");
            bool ok = same(*t, t->get(), want);
            for(uint32_t waited = 0; !ok && waited < within;) {
                const uint32_t step = std::min<uint32_t>(10, within - waited);
                advance(step);
                waited += step;
                ok = same(*t, t->get(), want);
            }
            if(ok) pass(what);
            else fail(what + ": it is " + t->get().format());
        }
    }
    return r;
}

} // namespace hml
