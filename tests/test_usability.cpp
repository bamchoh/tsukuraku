// The usability check (#368; src/usability.cpp): each rule on a small screen - found where it should be, not found
// where the design says it is fine (a stacked Start / Stop, a confirm popup, a long press, a label beside a lamp ...).
#include <doctest.h>
#include "alarm.hpp"
#include "lvgl_fixture.hpp"
#include "temp_dir.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "usability.hpp"
#include <algorithm>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

// The findings of one screen (built from this JSON) at 130 dpi, the default limits.
std::vector<UsabilityFinding> look_at(const char* screen_json, UsabilityLimits lim = {})
{
    UsabilityPass::start();
    json scr = json::parse(screen_json);
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen(jstr(scr, "name", ""), "none"));
    UsabilityPass pass(lim);
    pass.look(jstr(scr, "name", ""), "screens/s.json", "", false);
    UsabilityPass::stop();
    return pass.findings();
}
// The finding of this rule on the widget at this place ("" = none)
std::string text_of(const std::vector<UsabilityFinding>& fs, const std::string& path, const std::string& rule)
{
    for(const UsabilityFinding& f : fs) if(f.path == path && f.rule == rule) return f.text.empty() ? "?" : f.text;
    return "";
}
size_t count_rule(const std::vector<UsabilityFinding>& fs, const std::string& rule)
{
    return static_cast<size_t>(std::count_if(fs.begin(), fs.end(), [&](const UsabilityFinding& f) { return f.rule == rule; }));
}

} // namespace

TEST_CASE("usability: limits in mm through display.dpi - 48 x 80 px at 130 dpi, 61 x 101 at 165, gloves 56 x 96")
{
    UsabilityLimits a = UsabilityLimits::from(json::object());
    CHECK(a.px(a.touch_mm) == 48);
    CHECK(a.px(a.touch_text_mm) == 80);
    CHECK(a.px(a.gap_mm) == 8);
    CHECK(a.px(a.danger_mm) == 24);
    CHECK(a.px(a.font_mm) == 14);
    CHECK_FALSE(a.dpi_set);
    CHECK(a.text().find("assumed") != std::string::npos);
    UsabilityLimits b = UsabilityLimits::from(json::parse(R"({ "display": { "dpi": 165 } })"));
    CHECK(b.px(b.touch_mm) == 61);
    CHECK(b.px(b.touch_text_mm) == 101);
    CHECK(b.dpi_set);
    UsabilityLimits g = UsabilityLimits::from(json::parse(R"({ "usability": { "gloves": true, "skip": ["contrast"] } })"));
    CHECK(g.px(g.touch_mm) == 56);
    CHECK(g.px(g.touch_text_mm) == 96);
    CHECK(g.skip.count("contrast") == 1);
    UsabilityLimits own = UsabilityLimits::from(json::parse(R"({ "usability": { "gloves": true, "touch_mm": 9.4 } })"));
    CHECK(own.px(own.touch_mm) == 48);                          // (a limit set stays as set)
}

TEST_CASE("usability: small - by its kind: a text button 48 x 80, a symbol-only one 48 x 48, a switch by its short side")
{
    Runtime rt;
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "button", "x": 10, "y": 10, "w": 100, "h": 36, "text": "Start", "on_click": { "action": "goto", "screen": "s" } },
        { "type": "button", "x": 10, "y": 80, "w": 80, "h": 48, "text": "Start" },
        { "type": "button", "x": 10, "y": 150, "w": 48, "h": 48, "text": "" },
        { "type": "button", "x": 10, "y": 220, "w": 60, "h": 48, "text": "Menu" },
        { "type": "switch", "x": 200, "y": 10, "w": 80, "h": 40 },
        { "type": "slider", "x": 200, "y": 80, "w": 200, "h": 50 },
        { "type": "button", "x": 200, "y": 150, "w": 20, "h": 20, "usability": { "skip": ["small"] } } ] })j");
    CHECK(text_of(fs, "/children/0", "small") == "36 px (7.0 mm) high - 48 px (9.4 mm) to press with a finger");
    CHECK(text_of(fs, "/children/1", "small") == "");
    CHECK(text_of(fs, "/children/2", "small") == "");             // (a symbol only: 48 x 48)
    CHECK(text_of(fs, "/children/3", "small") == "60 px (11.7 mm) wide - 80 px (15.6 mm) for a widget with a text");
    CHECK(text_of(fs, "/children/4", "small") == "40 px (7.8 mm) high - 48 px (9.4 mm) to press with a finger");
    CHECK(text_of(fs, "/children/5", "small") == "");             // (long and thin on purpose: its short side is 50)
    CHECK(text_of(fs, "/children/6", "small") == "");             // (left out by the widget)
}

TEST_CASE("usability: small - a slider by what a finger takes of it: around its bar, not outside its panel nor on a widget beside it (#998)")
{
    Runtime rt;
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "slider", "x": 20, "y": 100, "w": 200, "h": 12 },
        { "type": "panel", "x": 300, "y": 20, "w": 200, "h": 30, "scrollable": false, "style": { "pad": 0, "border_width": 0 },
          "children": [ { "type": "slider", "x": 10, "y": 10, "w": 150, "h": 10 } ] },
        { "type": "slider", "x": 20, "y": 200, "w": 200, "h": 12 },
        { "type": "button", "x": 20, "y": 222, "w": 100, "h": 60, "text": "Start" } ] })j");
    CHECK(text_of(fs, "/children/0", "small") == "");
    CHECK(text_of(fs, "/children/1/children/0", "small") == "30 px (5.9 mm) high with the space around it - 48 px (9.4 mm) to press with a finger");
    CHECK(text_of(fs, "/children/2", "small") == "40 px (7.8 mm) high with the space around it - 48 px (9.4 mm) to press with a finger");
}

TEST_CASE("usability: small - gloves need more than what a thin slider takes (#998)")
{
    Runtime rt;
    const UsabilityLimits g = UsabilityLimits::from(json::parse(R"({ "usability": { "gloves": true } })"));
    CHECK(text_of(look_at(R"j({ "name": "s", "scrollable": false, "children": [ { "type": "slider", "x": 20, "y": 100, "w": 200, "h": 12 } ] })j", g), "/children/0", "small") ==
          "48 px (9.4 mm) high with the space around it - 56 px (10.9 mm) to press with a finger");
}

TEST_CASE("usability: close - two widgets to press under 8 px apart; one of a Start / Stop stacked and shown by turns is not compared")
{
    Runtime rt;
    rt.tag("run", TagType::Bool, 0);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "button", "x": 10, "y": 10, "w": 100, "h": 60, "text": "A" },
        { "type": "button", "x": 114, "y": 10, "w": 100, "h": 60, "text": "B" },
        { "type": "button", "x": 10, "y": 100, "w": 100, "h": 60, "text": "C" },
        { "type": "button", "x": 118, "y": 100, "w": 100, "h": 60, "text": "D" },
        { "type": "button", "x": 300, "y": 10, "w": 100, "h": 60, "text": "Go", "bind": { "visible": { "tag": "run", "eq": 0 } } },
        { "type": "button", "x": 300, "y": 10, "w": 100, "h": 60, "text": "Halt", "bind": { "visible": { "tag": "run", "eq": 1 } } },
        { "type": "button", "x": 300, "y": 100, "w": 100, "h": 60, "text": "On", "bind": { "visible": "run" } },
        { "type": "button", "x": 300, "y": 100, "w": 100, "h": 60, "text": "Off", "bind": { "hidden": "run" } } ] })j");
    CHECK(text_of(fs, "/children/0", "close") == "4 px (0.8 mm) from \"B\" - 8 px (1.6 mm) between two widgets to press");
    CHECK(text_of(fs, "/children/2", "close") == "");             // (8 px: enough)
    CHECK(text_of(fs, "/children/4", "close") == "");             // (never shown together)
    CHECK(text_of(fs, "/children/6", "close") == "");
    CHECK(count_rule(fs, "close") == 1);
}

TEST_CASE("usability: close - not two widgets that do the same when pressed, nor a layer shown by a bind over the whole of one")
{
    Runtime rt;
    rt.tag("demo", TagType::Bool, 0);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "button", "x": 10, "y": 10, "w": 100, "h": 60, "text": "P", "on_click": { "action": "goto", "screen": "a" } },
        { "type": "button", "x": 10, "y": 10, "w": 100, "h": 60, "text": "Q", "on_click": { "action": "goto", "screen": "a" } },
        { "type": "button", "x": 10, "y": 100, "w": 100, "h": 60, "text": "R", "on_click": { "action": "goto", "screen": "a" } },
        { "type": "button", "x": 114, "y": 100, "w": 100, "h": 60, "text": "S", "on_click": { "action": "goto", "screen": "b" } },
        { "type": "panel", "x": 0, "y": 0, "w": 320, "h": 240, "style": { "bg_opa": 0 },
          "bind": { "visible": "demo" }, "on_click": { "action": "set", "tag": "demo", "value": false } } ] })j");
    CHECK(text_of(fs, "/children/0", "close") == "");             // (both go to "a")
    CHECK(text_of(fs, "/children/2", "close") == "4 px (0.8 mm) from \"S\" - 8 px (1.6 mm) between two widgets to press");
    CHECK(count_rule(fs, "close") == 1);                          // (the layer over everything: not compared)

    // the same layer without a bind: always on top of the buttons, said
    const auto fs2 = look_at(R"j({ "name": "s2", "scrollable": false, "children": [
        { "type": "button", "x": 10, "y": 10, "w": 100, "h": 60, "text": "P" },
        { "type": "panel", "x": 0, "y": 0, "w": 320, "h": 240, "style": { "bg_opa": 0 }, "on_click": { "action": "goto", "screen": "a" } } ] })j");
    CHECK(count_rule(fs2, "close") == 1);
}

TEST_CASE("usability: danger - Stop beside Start; not a goto named Reset, not behind a confirm or a long press; the widget's own mark")
{
    Runtime rt;
    rt.tag("run", TagType::Bool, 0);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "button", "x": 10, "y": 10, "w": 100, "h": 60, "text": "Start", "on_click": { "action": "set", "tag": "run", "value": 1 } },
        { "type": "button", "x": 124, "y": 10, "w": 100, "h": 60, "text": "Stop", "on_click": { "action": "set", "tag": "run", "value": 0 } },
        { "type": "button", "x": 10, "y": 100, "w": 100, "h": 60, "text": "Main", "on_click": { "action": "goto", "screen": "s" } },
        { "type": "button", "x": 124, "y": 100, "w": 100, "h": 60, "text": "Reset view", "on_click": { "action": "goto", "screen": "s" } },
        { "type": "button", "x": 10, "y": 190, "w": 100, "h": 60, "text": "Main" },
        { "type": "button", "x": 124, "y": 190, "w": 100, "h": 60, "text": "Delete", "on_click": [ { "action": "popup", "screen": "confirm" } ] },
        { "type": "button", "x": 300, "y": 10, "w": 100, "h": 60, "text": "Main" },
        { "type": "button", "x": 414, "y": 10, "w": 100, "h": 60, "text": "Reset", "on_long_press": { "action": "set", "tag": "run", "value": 0 } },
        { "type": "button", "x": 300, "y": 100, "w": 100, "h": 60, "text": "Main" },
        { "type": "button", "x": 414, "y": 100, "w": 100, "h": 60, "text": "Purge", "usability": { "danger": true } },
        { "type": "button", "x": 300, "y": 190, "w": 100, "h": 60, "text": "Main" },
        { "type": "button", "x": 414, "y": 190, "w": 100, "h": 60, "text": "Clear", "on_click": { "action": "set", "tag": "run", "value": 0 }, "usability": { "danger": false } } ] })j");
    const UsabilityFinding* stop = nullptr;
    for(const UsabilityFinding& f : fs) if(f.path == "/children/1" && f.rule == "danger") stop = &f;
    REQUIRE(stop != nullptr);
    CHECK(stop->text == "14 px (2.7 mm) from \"Start\" - 24 px (4.7 mm) next to an action that stops, resets or deletes");
    CHECK(stop->danger);
    CHECK(stop->has_other);
    CHECK(stop->other_path == "/children/0");
    CHECK(fs.front().rule == "danger");                          // (dangerous ones first)
    CHECK(text_of(fs, "/children/3", "danger") == "");            // (only goes to a screen)
    CHECK(text_of(fs, "/children/5", "danger") == "");            // (a popup to confirm)
    CHECK(text_of(fs, "/children/7", "danger") == "");            // (a long press only)
    CHECK(text_of(fs, "/children/9", "danger") != "");            // (the widget says so)
    CHECK(text_of(fs, "/children/11", "danger") == "");           // (the widget says it is not)
    CHECK(count_rule(fs, "danger") == 2);
    CHECK(count_rule(fs, "close") == 0);
}

TEST_CASE("usability: colour alone - a lamp on a tag, nothing else on it; not when a label beside it tells the same tag")
{
    Runtime rt;
    rt.tag("pump", TagType::Bool, 0);
    rt.tag("fan", TagType::Bool, 0);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "led", "x": 10, "y": 10, "w": 20, "h": 20, "bind": { "on": "pump" } },
        { "type": "led", "x": 10, "y": 60, "w": 20, "h": 20, "bind": { "on": "fan" } },
        { "type": "label", "x": 36, "y": 60, "bind": { "text": { "tag": "fan", "map": { "0": "Stopped", "1": "Running" } } } },
        { "type": "panel", "x": 100, "y": 10, "w": 60, "h": 60, "bind": { "bg_color": { "tag": "pump", "map": { "0": "#808080", "1": "#00c853" } } },
          "usability": { "skip": ["colour"] } } ] })j");
    CHECK(text_of(fs, "/children/0", "colour") == "only its colour follows \"pump\" - add a text or a symbol that changes with it");
    CHECK(text_of(fs, "/children/1", "colour") == "");
    CHECK(text_of(fs, "/children/3", "colour") == "");
}

TEST_CASE("usability: colour alone - an alarm list without the severity column, when the alarms have more than one severity")
{
    Runtime rt;
    hmltest::TempDir t{ "hml_usability_alarms" };
    rt.tag("a", TagType::Bool, 0);
    const char* const lists = R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "alarm_list", "x": 0, "y": 0, "w": 300, "h": 60 }, { "type": "alarm_list", "x": 0, "y": 70, "w": 300, "h": 60, "columns": ["severity", "message"] },
        { "type": "alarm_list", "x": 0, "y": 140, "w": 300, "h": 60, "severity": "critical" } ] })j";
    json two = json::parse(R"j({ "items": [ { "name": "x", "tag": "a", "severity": "critical" }, { "name": "y", "tag": "a", "severity": "warning" } ] })j");
    REQUIRE(alarms().load(&two, t.path().generic_string()) == 2);
    const auto fs = look_at(lists);
    CHECK(text_of(fs, "/children/0", "colour") == "how severe an alarm is shows only in the colour of its row - add \"severity\" to \"columns\"");
    CHECK(text_of(fs, "/children/1", "colour") == "");
    CHECK(text_of(fs, "/children/2", "colour") == "");            // (one severity only)
    ui().unload_all();
    json one = json::parse(R"j({ "items": [ { "name": "x", "tag": "a", "severity": "warning" } ] })j");
    REQUIRE(alarms().load(&one, t.path().generic_string()) == 1);
    CHECK(text_of(look_at(lists), "/children/0", "colour") == "");
    alarms().clear();
}

TEST_CASE("usability: a text drawn over another text - also one a bind shows later; not two that are never there together, nor one on a panel of its own")
{
    Runtime rt;
    rt.tag("z", TagType::Float, 10, 0, 150);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "label", "x": 0, "y": 0, "text": "150.0 mm", "style": { "font": 40 } },
        { "type": "label", "name": "end", "x": 0, "y": 24, "text": "Bottom end", "bind": { "visible": { "tag": "z", "ge": 150 } } },
        { "type": "label", "name": "low", "x": 0, "y": 100, "text": "Low", "bind": { "visible": { "tag": "z", "lt": 20 } } },
        { "type": "label", "name": "high", "x": 0, "y": 100, "text": "High", "bind": { "visible": { "tag": "z", "ge": 20 } } },
        { "type": "label", "x": 0, "y": 150, "text": "Under the note" },
        { "type": "panel", "x": 0, "y": 150, "w": 200, "h": 40, "bind": { "visible": { "tag": "z", "ge": 100 } }, "style": { "bg_color": "#333333", "bg_opa": 255 },
          "children": [ { "type": "label", "text": "Note" } ] },
        { "type": "panel", "x": 220, "y": 100, "w": 90, "h": 100, "flex": "column", "scrollable": false, "children": [ { "type": "label", "text": "First" },
          { "type": "label", "text": "Later", "bind": { "visible": { "tag": "z", "ge": 100 } } } ] },
        { "type": "label", "x": 220, "y": 0, "text": "Title", "style": { "font": 16 } },
        { "type": "label", "x": 220, "y": 16, "text": "xxxx", "style": { "font": 40 } } ] })j");
    CHECK(text_of(fs, "/children/1", "text") == "drawn over the text \"150.0 mm\" (/children/0) - move one of them");
    for(const char* p : { "/children/0", "/children/2", "/children/3", "/children/4", "/children/5/children/0", "/children/6/children/1", "/children/7", "/children/8" }) CHECK_MESSAGE(text_of(fs, p, "text") == "", p);
}

TEST_CASE("usability: contrast - grey on grey, a half-transparent panel counted as it looks, a disabled widget left out")
{
    Runtime rt;
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "style": { "bg_color": "#ffffff" }, "children": [
        { "type": "panel", "x": 10, "y": 10, "w": 200, "h": 50, "style": { "bg_color": "#e0e0e0", "border_width": 0 }, "children": [
            { "type": "label", "text": "Temp", "style": { "text_color": "#9e9e9e" } } ] },
        { "type": "panel", "x": 10, "y": 80, "w": 200, "h": 50, "style": { "bg_color": "#e0e0e0", "border_width": 0 }, "children": [
            { "type": "label", "text": "Temp", "style": { "text_color": "#000000" } } ] },
        { "type": "panel", "x": 10, "y": 150, "w": 200, "h": 50, "style": { "bg_color": "#000000", "bg_opa": 50, "border_width": 0 }, "children": [
            { "type": "label", "text": "Half", "style": { "text_color": "#ffffff" } } ] },
        { "type": "button", "x": 220, "y": 10, "w": 90, "h": 50, "text": "Dim", "disabled": true, "style": { "text_color": "#c0c0c0" } } ] })j");
    CHECK(text_of(fs, "/children/0/children/0", "contrast").rfind("contrast 2.0 : 1 (#9e9e9e on #e0e0e0) - 4.5 or more", 0) == 0);
    CHECK(text_of(fs, "/children/1/children/0", "contrast") == "");
    CHECK(text_of(fs, "/children/2/children/0", "contrast").rfind("contrast ", 0) == 0);   // (white on the grey the half-black panel makes)
    CHECK(text_of(fs, "/children/3", "contrast") == "");          // (disabled: dim on purpose)
    CHECK(text_of(fs, "/children/3", "text") == "");
}

TEST_CASE("usability: contrast - what a container cuts off is not behind a text beside it")
{
    // a list whose second row lies below its edge, under the heading that follows (not drawn there); the same row in a
    // panel that lets it out is drawn, and counts
    Runtime rt;
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "style": { "bg_color": "#ffffff" }, "children": [
        { "type": "panel", "x": 10, "y": 10, "w": 120, "h": 50, "style": { "pad": 0, "border_width": 0, "bg_color": "#ffffff" }, "children": [
            { "type": "panel", "x": 0, "y": 50, "w": 120, "h": 50, "style": { "bg_color": "#000000", "border_width": 0 } } ] },
        { "type": "label", "x": 20, "y": 70, "text": "Earlier", "style": { "text_color": "#000000" } },
        { "type": "panel", "x": 150, "y": 10, "w": 120, "h": 50, "overflow": 60, "scrollable": false, "style": { "pad": 0, "border_width": 0, "bg_color": "#ffffff" }, "children": [
            { "type": "panel", "x": 0, "y": 50, "w": 120, "h": 50, "style": { "bg_color": "#000000", "border_width": 0 } } ] },
        { "type": "label", "x": 160, "y": 70, "text": "Over", "style": { "text_color": "#000000" } } ] })j");
    CHECK(text_of(fs, "/children/1", "contrast") == "");
    CHECK(text_of(fs, "/children/3", "contrast").rfind("contrast 1.0 : 1", 0) == 0);
}

TEST_CASE("usability: contrast - the text and the panel it is in change with one tag: each value is looked at as it is drawn")
{
    Runtime rt;
    rt.tag("st", TagType::Int, 0);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "panel", "x": 10, "y": 10, "w": 200, "h": 50, "bind": { "bg_color": { "tag": "st", "map": { "0": "#1b5e20", "2": "#f9a825", "default": "#1b5e20" } } }, "children": [
            { "type": "label", "text": "Both", "bind": { "text_color": { "tag": "st", "map": { "2": "#0e141b", "default": "#ffffff" } } } } ] },
        { "type": "panel", "x": 10, "y": 80, "w": 200, "h": 50, "bind": { "bg_color": { "tag": "st", "map": { "0": "#1b5e20", "2": "#fdd835" } } }, "children": [
            { "type": "panel", "w": 150, "h": 30, "style": { "bg_opa": 0, "pad": 0 }, "children": [
                { "type": "label", "text": "Panel only", "style": { "text_color": "#ffffff" } } ] } ] } ] })j");
    CHECK(text_of(fs, "/children/0/children/0", "contrast") == "");                   // (dark on yellow, white on green)
    CHECK(text_of(fs, "/children/1/children/0/children/0", "contrast") == "contrast 1.4 : 1 (#ffffff on #fdd835) (when \"st\" is 2) - 4.5 or more");
}

TEST_CASE("usability: contrast - a value at which the text is not shown is not looked at")
{
    Runtime rt;
    rt.tag("st", TagType::Int, 0);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "panel", "x": 10, "y": 10, "w": 200, "h": 50, "bind": { "bg_color": { "tag": "st", "map": { "0": "#1b5e20", "2": "#fdd835" } } }, "children": [
            { "type": "label", "text": "Run", "style": { "text_color": "#ffffff" }, "bind": { "visible": { "tag": "st", "eq": 0 } } } ] } ] })j");
    CHECK(text_of(fs, "/children/0/children/0", "contrast") == "");
}

TEST_CASE("usability: small - an alarm banner that acknowledges when pressed is a widget to press; one that only shows is not")
{
    Runtime rt;
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "alarm_banner", "x": 10, "y": 10, "w": 300, "h": 36, "ack_on_tap": true },
        { "type": "alarm_banner", "x": 10, "y": 100, "w": 300, "h": 36 } ] })j");
    CHECK(text_of(fs, "/children/0", "small") == "36 px (7.0 mm) high - 48 px (9.4 mm) to press with a finger");
    CHECK(text_of(fs, "/children/1", "small") == "");
}

TEST_CASE("usability: text - a small font; a text that does not fit its button; a bound value at its tag's max")
{
    Runtime rt;
    rt.tag("count", TagType::Int, 0, 0, 1000000);
    const auto fs = look_at(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "label", "x": 10, "y": 10, "text": "small", "style": { "font": 12 } },
        { "type": "button", "x": 10, "y": 60, "w": 80, "h": 50, "text": "A rather long text" },
        { "type": "label", "x": 10, "y": 140, "w": 40, "long_mode": "clip", "bind": { "text": { "tag": "count", "format": "%d" } } },
        { "type": "label", "x": 10, "y": 200, "text": "fine", "style": { "font": 16 } } ] })j");
    CHECK(text_of(fs, "/children/0", "text") == "font 12 px (2.3 mm) - 14 px (2.7 mm) or more");
    CHECK(text_of(fs, "/children/1", "text").rfind("cut: \"A rather long text\" needs ", 0) == 0);
    CHECK(text_of(fs, "/children/2", "text").rfind("cut: \"1000000\" needs ", 0) == 0);
    CHECK(text_of(fs, "/children/3", "text") == "");
    CHECK(tags().find("count")->get().num == 0);                                    // (the tag's value is shown again after the samples)
}

TEST_CASE("usability: text - a number without min / max: not a finding, but one line says at which value it would be cut")
{
    Runtime rt;
    rt.tag("ng", TagType::Int, 0);
    rt.tag("roomy", TagType::Int, 0);
    rt.tag("bounded", TagType::Int, 0, 0, 99);
    rt.tag("state", TagType::Int, 0);
    rt.tag("own", TagType::Int, 0);
    UsabilityPass::start();
    json scr = json::parse(R"j({ "name": "s", "scrollable": false, "style": { "pad": 0 }, "children": [
        { "type": "label", "x": 10, "y": 10, "w": 60, "long_mode": "clip", "bind": { "text": { "tag": "ng", "format": "%d" } }, "style": { "font": 20 } },
        { "type": "label", "x": 10, "y": 40, "w": 36, "long_mode": "clip", "bind": { "text": { "tag": "ng", "format": "%d" } }, "style": { "font": 20 } },
        { "type": "label", "x": 10, "y": 70, "w": 200, "long_mode": "clip", "bind": { "text": { "tag": "roomy", "format": "%d" } }, "style": { "font": 20 } },
        { "type": "label", "x": 10, "y": 100, "w": 36, "long_mode": "clip", "bind": { "text": { "tag": "bounded", "format": "%d" } }, "style": { "font": 20 } },
        { "type": "label", "x": 10, "y": 130, "w": 36, "long_mode": "clip", "bind": { "text": { "tag": "state", "map": { "0": "a", "1": "b" } } }, "style": { "font": 20 } },
        { "type": "label", "x": 10, "y": 160, "w": 36, "long_mode": "clip", "bind": { "text": { "tag": "own", "format": "%d" } }, "style": { "font": 20 }, "usability": { "skip": ["text"] } } ] })j");
    REQUIRE(ui().build_screen(scr, "") != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    UsabilityPass pass{UsabilityLimits{}};
    pass.look("s", "screens/s.json", "", false);
    UsabilityPass::stop();
    CHECK(count_rule(pass.findings(), "text") == 0);
    // (the narrower of its two labels says it: 999 fits in 36 px, 9999 does not)
    REQUIRE(pass.unbounded().size() == 1);
    CHECK(pass.unbounded().count("ng") == 1);
    CHECK(pass.unbounded().at("ng") == 9999);
    const std::vector<std::string> lines = usability_lines(pass);
    CHECK(lines.back() == "  numbers without \"min\" / \"max\" on their tag, looked at with the value they have; cut at: ng 9999");
    CHECK(usability_json(pass)["unbounded"] == json::parse(R"j([ { "tag": "ng", "cut_at": 9999 } ])j"));
    CHECK(tags().find("ng")->get().num == 0);                                       // (its own value is shown again)
}

TEST_CASE("usability: text - many numbers without min / max: the line names eight, the soonest cut first; the JSON has all")
{
    Runtime rt;
    json kids = json::array();
    for(int i = 0; i < 10; i++) {
        const std::string n = "n" + std::to_string(i);
        rt.tag(n, TagType::Int, 0);
        kids.push_back({ { "type", "label" }, { "x", 10 }, { "y", 4 + 23 * i }, { "w", i == 9 ? 24 : 36 }, { "long_mode", "clip" },
                         { "bind", { { "text", { { "tag", n }, { "format", "%d" } } } } }, { "style", { { "font", 20 } } } });
    }
    UsabilityPass::start();
    json scr{ { "name", "s" }, { "scrollable", false }, { "children", kids } };
    REQUIRE(ui().build_screen(scr, "") != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    UsabilityPass pass{UsabilityLimits{}};
    pass.look("s", "screens/s.json", "", false);
    UsabilityPass::stop();
    const std::string last = usability_lines(pass).back();
    CHECK(last.substr(last.find("cut at: ")) == "cut at: n9 999, n0 9999, n1 9999, n2 9999, n3 9999, n4 9999, n5 9999, n6 9999 and 2 more");
    CHECK(usability_json(pass)["unbounded"].size() == 10);
}

TEST_CASE("usability: --check --json form - box, other, rule, language")
{
    Runtime rt;
    UsabilityPass::start();
    json scr = json::parse(R"j({ "name": "s", "scrollable": false, "children": [
        { "type": "button", "x": 10, "y": 10, "w": 100, "h": 36, "text": "Start" } ] })j");
    REQUIRE(ui().build_screen(scr, "") != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    UsabilityLimits lim;
    lim.skip.insert("contrast");                                 // (white on the theme's blue: 3.1 : 1 - another test)
    UsabilityPass pass(lim);
    pass.look("s", "screens/s.json", "", false);
    UsabilityPass::stop();
    const json j = usability_json(pass);
    REQUIRE(j["items"].size() == 1);
    const json& it = j["items"][0];
    CHECK(it["rule"] == "small");
    CHECK(it["path"] == "/children/0");
    CHECK(it["box"] == json::array({ 10, 10, 100, 36 }));
    CHECK(it["lang"].is_null());
    CHECK(it["template"].is_null());
    CHECK(j["limits"]["touch_px"] == 48);
    const std::vector<std::string> lines = usability_lines(pass);
    REQUIRE(lines.size() == 3);
    CHECK(lines[0].rfind("usability (1 found; dpi 130 (assumed", 0) == 0);
    CHECK(lines[1] == "  screens/s.json: \"Start\" (button, /children/0):");
    CHECK(lines[2] == "    - 36 px (7.0 mm) high - 48 px (9.4 mm) to press with a finger");
}

TEST_CASE("usability: the example text of an empty field is the field's text colour, a third lighter - readable (#730)")
{
    Runtime rt;
    json scr = json::parse(R"j({ "name": "ph", "children": [ { "type": "textarea", "placeholder": "type here", "x": 10, "y": 10, "w": 160, "h": 40 } ] })j");
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    lv_obj_t* ta = lv_obj_get_child(s, 0);
    CHECK(lv_color_eq(lv_obj_get_style_text_color(ta, LV_PART_TEXTAREA_PLACEHOLDER), lv_obj_get_style_text_color(ta, LV_PART_MAIN)));
    CHECK(lv_obj_get_style_text_opa(ta, LV_PART_TEXTAREA_PLACEHOLDER) == 166);
}
