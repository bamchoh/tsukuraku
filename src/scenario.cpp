// A scenario: steps run against a project without a window (scenario.hpp, #491 stage 2).
#include "scenario.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include "alarm.hpp"
#include "alarm_view.hpp"
#include "driver.hpp"
#include "script_pointer.hpp"
#include "ui.hpp"
#include "project.hpp"
#include "tag.hpp"
#include "users.hpp"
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

// the comparisons of an "expect" (the names of a "bind" with a condition)
constexpr const char* kCompare[] = { "gt", "ge", "lt", "le", "ne" };

bool compares(const std::string& op, const Tag& t, const Value& have, double want)
{
    const bool eq = same(t, have, Value::number(want, TagType::Float));
    if(op == "ne") return !eq;
    if(op == "ge") return eq || have.num > want;
    if(op == "le") return eq || have.num < want;
    return !eq && (op == "gt" ? have.num > want : have.num < want);
}

} // namespace

std::vector<std::string> scenario_problems(const json& scenario)
{
    std::vector<std::string> out;
    if(!scenario.is_object()) { out.push_back("a scenario is an object: { \"name\": ..., \"steps\": [ ... ] }"); return out; }
    for(auto it = scenario.begin(); it != scenario.end(); ++it)
        if(it.key() != "name" && it.key() != "steps" && it.key() != "simulation" && it.key().rfind('_', 0) != 0) out.push_back("unknown key \"" + it.key() + "\" (name, simulation, steps)");
    if(const json* sim = jget(scenario, "simulation")) {
        if(!sim->is_boolean()) out.push_back("\"simulation\": true or false");
        else if(sim->get<bool>() && !simulation_on(project().section("simulation"))) out.push_back("\"simulation\": the project has no \"simulation\" that is on");
    }
    const json* steps = jget(scenario, "steps");
    if(!steps || !steps->is_array() || steps->empty()) { out.push_back("\"steps\": a list of steps is needed"); return out; }
    for(size_t i = 0; i < steps->size(); i++) {
        const json& s = (*steps)[i];
        const std::string at = step_name(i);
        if(!s.is_object()) { out.push_back(at + ": a step is an object ({ \"set\": ... }, { \"press\": ... }, { \"login\": ... }, { \"wait\": ... }, { \"expect\": ... })"); continue; }
        int kinds = 0;
        for(auto it = s.begin(); it != s.end(); ++it) {
            const std::string& k = it.key();
            if(k == "set" || k == "press" || k == "login" || k == "wait" || k == "expect") kinds++;
            else if(k == "within_ms") { if(!s.contains("expect")) out.push_back(at + ": \"within_ms\" belongs to an \"expect\""); }
            else if(k == "hold_ms") { if(!s.contains("press")) out.push_back(at + ": \"hold_ms\" belongs to a \"press\""); }
            else if(k.rfind('_', 0) != 0) out.push_back(at + ": unknown key \"" + k + "\" (set, press, login, wait, expect, within_ms, hold_ms)");
        }
        if(kinds != 1) { out.push_back(at + ": one of \"set\", \"press\", \"login\", \"wait\", \"expect\" (" + std::to_string(kinds) + " given)"); continue; }
        if(const json* p = jget(s, "press"); p && (!p->is_string() || p->get_ref<const std::string&>().empty()))
            out.push_back(at + ": \"press\": the \"name\" of a widget");
        if(const json* l = jget(s, "login")) {
            if(!l->is_string()) out.push_back(at + ": \"login\": the name of a user (\"\": nobody)");
            else if(const std::string& name = l->get_ref<const std::string&>(); !name.empty()) {
                std::string names;
                bool found = false;
                for(const UserInfo& u : users().list()) { found = found || iequals(u.name, name); names += (names.empty() ? "" : ", ") + u.name; }
                if(!found) out.push_back(at + ": \"login\": no user \"" + name + "\" (" + (names.empty() ? "the project has no users" : names) + ")");
            }
        }
        if(const json* h = jget(s, "hold_ms"); h && !wait_ms(*h)) out.push_back(at + ": \"hold_ms\": the time in ms, 0 .. " + std::to_string(kMaxWaitMs));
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
            static const char* forms = "{ \"tag\": ..., \"value\": ... }, { \"screen\": ... }, { \"popup\": ... }, { \"alarm\": ..., \"active\": ... }";
            if(!e->is_object()) { out.push_back(at + ": \"expect\": " + forms); continue; }
            const char* kind = e->contains("tag") ? "tag" : e->contains("screen") ? "screen" : e->contains("popup") ? "popup" : e->contains("alarm") ? "alarm" : "";
            const std::string k(kind);
            const std::set<std::string> keys = k == "tag" ? std::set<std::string>{ "tag", "value", "gt", "ge", "lt", "le", "ne" } : k == "alarm" ? std::set<std::string>{ "alarm", "active" }
                                                                                                       : std::set<std::string>{ k };
            if(k.empty()) { out.push_back(at + ": \"expect\": " + forms); continue; }
            for(auto it = e->begin(); it != e->end(); ++it)
                if(!keys.count(it.key())) out.push_back(at + ": expect " + k + ": unknown key \"" + it.key() + "\"");
            if(k == "screen" || k == "popup") {
                const json& v = (*e)[k];
                bool popup = false;
                if(!v.is_string() || (k == "screen" && v.get_ref<const std::string&>().empty())) out.push_back(at + ": expect " + k + ": the name of a " + k + (k == "popup" ? " (\"\": none is open)" : ""));
                else if(v.get_ref<const std::string&>().empty()) {}
                else if(!ui().has_screen(v.get<std::string>(), &popup)) out.push_back(at + ": expect " + k + ": unknown screen \"" + v.get<std::string>() + "\"");
                else if(popup != (k == "popup")) out.push_back(at + ": expect " + k + ": \"" + v.get<std::string>() + "\" is " + (popup ? "a popup (expect popup)" : "no popup (expect screen)"));
                continue;
            }
            if(k == "alarm") {
                const json& v = (*e)["alarm"];
                const json* active = jget(*e, "active");
                if(!v.is_string() || !alarms().status(v.get<std::string>())) out.push_back(at + ": expect alarm: unknown alarm " + value_text(v));
                if(!active || !active->is_boolean()) out.push_back(at + ": expect alarm: \"active\": true or false");
                continue;
            }
            const std::string tag = jstr(*e, "tag", "");
            const json* value = jget(*e, "value");
            const Tag* t = tags().find(tag);
            std::string why;
            if(tag.empty()) out.push_back(at + ": expect: \"tag\" is needed");
            else if(!t) out.push_back(at + ": expect: unknown tag \"" + tag + "\"");
            bool compared = false;
            for(const char* op : kCompare)
                if(const json* c = jget(*e, op)) {
                    if(!c->is_number()) out.push_back(at + ": expect: \"" + op + "\": a number");
                    compared = true;
                }
            if(compared) {
                if(value) out.push_back(at + ": expect: \"value\" or a comparison (gt, ge, lt, le, ne), not both");
                if(t && t->type() == TagType::String) out.push_back(at + ": expect: \"" + tag + "\" holds a text: compare it with \"value\"");
                continue;
            }
            if(!value) out.push_back(at + ": expect: \"value\" (or gt, ge, lt, le, ne) is needed");
            else if(!plain_value(*value)) out.push_back(at + ": expect: \"value\" is true / false, a number or a text");
            else if(t && !wanted(*t, *value, &why)) out.push_back(at + ": expect: \"" + tag + "\" never holds " + value_text(*value) + ": " + why);
        }
    }
    return out;
}

namespace {

bool within(lv_obj_t* obj, lv_obj_t* outer)
{
    for(lv_obj_t* p = obj; p; p = lv_obj_get_parent(p)) if(p == outer) return true;
    return false;
}

// What a widget is called in a line: its "name", else the name of what it is in
std::string widget_text(lv_obj_t* obj)
{
    if(const std::string n = ui().widget_name(obj); !n.empty()) return "\"" + n + "\"";
    for(lv_obj_t* p = lv_obj_get_parent(obj); p; p = lv_obj_get_parent(p))
        if(const std::string n = ui().widget_name(p); !n.empty()) return "a widget in \"" + n + "\"";
    // (a popup takes every touch outside its box too: its backdrop is on the top layer)
    if(within(obj, lv_layer_top()) && !ui().open_popups().empty()) return "the popup \"" + ui().open_popups().back() + "\"";
    return "another widget";
}

// The widget a finger at p presses, as LVGL looks for it: the top layer (popups) first, then the screen
lv_obj_t* pressed_at(const lv_point_t& p)
{
    if(lv_obj_t* hit = lv_indev_search_obj(lv_layer_top(), const_cast<lv_point_t*>(&p))) return hit;
    return lv_indev_search_obj(lv_screen_active(), const_cast<lv_point_t*>(&p));
}

} // namespace

ScenarioResult run_scenario(const json& scenario, const std::function<void(uint32_t ms)>& advance)
{
    ScenarioResult r;
    const std::vector<std::string> problems = scenario_problems(scenario);
    if(!problems.empty()) {
        for(const std::string& p : problems) r.lines.push_back("FAIL " + p);
        r.failed = static_cast<int>(problems.size());
        return r;
    }
    // "simulation": true - the project's own, while the steps run (the PLCs' tags stay memory)
    struct Simulated {
        DriverRegistry reg;
        ~Simulated() { reg.stop_all(); }
    } simulated;
    if(jbool(scenario, "simulation", false)) {
        simulated.reg.register_builtins();
        const json one = simulation_driver(*project().section("simulation"));
        simulated.reg.load(&one);
    }
    // the finger: a pointer device as a touch screen is one (made at the first press, gone at the end)
    ScriptPointer finger;
    lv_indev_t* indev = nullptr;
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
        else if(const json* p = jget(s, "press")) {
            // pressed as a finger presses it: at its middle, through the input device - what covers it, a level the user
            // does not have, a disabled widget keep the press from it as on the device (said, and nothing is pressed)
            const std::string name = p->get<std::string>();
            const uint32_t hold = jget(s, "hold_ms") ? static_cast<uint32_t>(s["hold_ms"].get<double>()) : 80;
            const std::string what = "press \"" + name + "\"" + (jget(s, "hold_ms") ? " for " + std::to_string(hold) + " ms" : "");
            advance(0);
            // (a person presses what is there: while a screen changes - 250 ms - the display takes no touch)
            auto changing = [] {
                lv_display_t* d = lv_display_get_default();
                return lv_display_get_screen_loading(d) || lv_display_get_screen_prev(d);
            };
            for(uint32_t waited = 0; changing() && waited < 2000; waited += 10) advance(10);
            alarm_banners_refresh();                      // (a banner shows an alarm up to 250 ms late: the press found it empty)
            const std::vector<lv_obj_t*> found = ui().named_widgets(name);
            if(found.empty()) { fail(what + ": no widget of that name is shown (screen \"" + ui().current_screen().value_or("") + "\")"); continue; }
            if(found.size() > 1) { fail(what + ": " + std::to_string(found.size()) + " widgets of that name are shown - give each its own name"); continue; }
            lv_obj_t* obj = found.front();
            lv_obj_update_layout(obj);
            lv_area_t a;
            lv_obj_get_coords(obj, &a);
            const lv_point_t mid{ (a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2 };
            if(!ui().operable(obj)) { fail(what + ": the user who is logged in may not operate it (its \"level\")"); continue; }
            if(lv_obj_has_state(obj, LV_STATE_DISABLED)) { fail(what + ": it is disabled"); continue; }
            lv_obj_t* hit = pressed_at(mid);
            if(!hit || !within(hit, obj)) { fail(what + ": " + (hit ? widget_text(hit) : std::string("nothing")) + " is pressed there (at " + std::to_string(mid.x) + "," + std::to_string(mid.y) + ")"); continue; }
            if(!indev) indev = finger.create([]() -> uint32_t { return lv_tick_get(); });
            finger.add({ mid.x, mid.y, lv_tick_get(), hold });
            for(uint32_t waited = 0; finger.busy() && waited < hold + 5000; waited += 10) advance(10);
            advance(0);
            pass(what);
        }
        else if(const json* l = jget(s, "login")) {
            // a user without typing the PIN; the login screen, when it is open, goes on as after a good PIN. Nobody: as
            // the operator logs out (a screen that asks for a level closes)
            const std::string name = l->get<std::string>();
            if(name.empty()) users().logout();
            else users().preview_as(name);
            advance(0);
            pass(name.empty() ? std::string("login: nobody") : "login \"" + name + "\"");
        }
        else if(const json* w = jget(s, "wait")) {
            const uint32_t ms = static_cast<uint32_t>(w->get<double>());
            advance(ms);
            pass("wait " + std::to_string(ms) + " ms");
        }
        else if(const json* e = jget(s, "expect")) {
            // what is looked at, what it should be and what it is
            std::string what;
            std::function<bool(std::string&)> holds;
            const bool compared = e->contains("tag") && !e->contains("value");
            if(compared) {
                const std::string tag = jstr(*e, "tag", "");
                const Tag* t = tags().find(tag);
                std::vector<std::pair<std::string, double>> all;
                what = "expect " + tag;
                for(const char* op : kCompare)
                    if(const json* c = jget(*e, op)) { all.emplace_back(op, c->get<double>()); what += std::string(" ") + op + " " + value_text(*c); }
                holds = [t, all](std::string& is) {
                    is = t->get().format();
                    return std::all_of(all.begin(), all.end(), [&](const auto& c) { return compares(c.first, *t, t->get(), c.second); });
                };
            }
            else if(e->contains("tag")) {
                const std::string tag = jstr(*e, "tag", "");
                const Tag* t = tags().find(tag);
                const Value want = *wanted(*t, (*e)["value"], nullptr);
                what = "expect " + tag + " = " + want.format();
                holds = [t, want](std::string& is) { is = t->get().format(); return same(*t, t->get(), want); };
            }
            else if(e->contains("screen")) {
                const std::string want = (*e)["screen"].get<std::string>();
                what = "expect screen \"" + want + "\"";
                holds = [want](std::string& is) { is = "\"" + ui().current_screen().value_or("") + "\""; return ui().current_screen().value_or("") == want; };
            }
            else if(e->contains("popup")) {
                const std::string want = (*e)["popup"].get<std::string>();
                what = want.empty() ? "expect no popup" : "expect popup \"" + want + "\" open";
                holds = [want](std::string& is) {
                    const std::vector<std::string> open = ui().open_popups();
                    std::string list;
                    for(const std::string& o : open) list += (list.empty() ? "" : ", ") + o;
                    is = open.empty() ? "none is open" : "open: " + list;
                    return want.empty() ? open.empty() : std::find(open.begin(), open.end(), want) != open.end();
                };
            }
            else {
                const std::string want = (*e)["alarm"].get<std::string>();
                const bool active = (*e)["active"].get<bool>();
                what = "expect alarm \"" + want + "\" " + (active ? "active" : "not active");
                holds = [want, active](std::string& is) { const bool a = alarms().active(want); is = a ? "it is active" : "it is not"; return a == active; };
            }
            const uint32_t within = jget(s, "within_ms") ? static_cast<uint32_t>(s["within_ms"].get<double>()) : 0;
            if(within) what += " within " + std::to_string(within) + " ms";
            std::string is;
            bool ok = holds(is);
            for(uint32_t waited = 0; !ok && waited < within;) {
                const uint32_t step = std::min<uint32_t>(10, within - waited);
                advance(step);
                waited += step;
                ok = holds(is);
            }
            if(ok) pass(what + (compared ? ": it is " + is : ""));      // (how far it got: the next limit is written from it)
            else fail(what + ": " + (e->contains("tag") ? "it is " + is : is));
        }
    }
    if(indev) lv_indev_delete(indev);
    return r;
}

} // namespace hml
