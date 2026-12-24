// hml_runtime --check (check.hpp): what is wrong in a project, found from its files.
#include <doctest.h>
#include "check.hpp"
#include "check_internal.hpp"
#include "driver.hpp"
#include "jsonutil.hpp"
#include "lvgl_fixture.hpp"
#include "screenshot.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef HML_TEST_SOURCE_DIR
#  error "HML_TEST_SOURCE_DIR must point at the repository root"
#endif

using namespace hml;
namespace fs = std::filesystem;

namespace {

struct Proj {
    hmltest::TempDir tmp{ "hml_check_test" };
    fs::path dir = tmp.path();
    Proj()
    {
        fs::create_directories(dir / "screens");
    }
    void write(const std::string& rel, const std::string& text)
    {
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
    }
    std::vector<std::string> check(std::vector<std::string>* screens = nullptr)
    {
        std::vector<std::string> out;
        for(const CheckProblem& p : check_project((dir / "project.json").generic_string(), screens)) out.push_back(p.line());
        return out;
    }
};

bool has(const std::vector<std::string>& lines, const std::string& part)
{
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
}

const char* kProject = R"json({
  "start_screen": "a", "languages": ["ja", "en"],
  "tags": [ { "name": "temp", "type": "float" }, { "name": "run", "type": "bool" } ],
  "texts": { "title": { "ja": "T", "en": "T" } },
  "scripts": [ { "name": "reset", "code": "tag.run = false" } ],
  "data_log": { "groups": [ { "name": "g", "tags": ["temp"] } ] },
  "drivers": [ { "type": "sim", "items": [ { "tag": "temp" }, { "tag": "ghost" } ], "status_tag": "nobody" } ],
  "screens": [ "screens/a.json", "screens/p.json" ] })json";

} // namespace

TEST_CASE("check: a correct project has no problems; the screens are named")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "temp", "type": "float" } ],
        "screens": [ "screens/a.json", { "name": "inline", "children": [ { "type": "label", "bind": "temp" } ] } ] })json");
    p.write("screens/a.json", R"json({ // comments are allowed
        "name": "a", "style": { "bg_color": "#000" }, "children": [
        { "type": "panel", "flex": "row", "_note": "ignored", "children": [
          { "type": "label", "text": "@not_an_id_without_texts", "bind": { "text": { "tag": "temp", "format": "%.1f" }, "visible": { "tag": "temp", "gt": { "tag": "temp" } } } },
          { "type": "button", "text": "Go", "on_click": [ { "action": "goto", "screen": "inline", "anim": "fade" }, { "action": "set", "tag": "sys.lang", "value": "en" } ] } ] } ] })json");
    std::vector<std::string> screens;
    const auto lines = p.check(&screens);
    for(const auto& l : lines) MESSAGE(l);
    CHECK(lines.empty());
    CHECK(screens == std::vector<std::string>{ "a", "inline" });
}

TEST_CASE("check: an SVG picture that LVGL would not show is said (#690)")
{
    Proj p;
    p.write("project.json", kProject);
    p.write("ok.svg", R"(<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20"><rect width="20" height="20" fill="red"/></svg>)");
    p.write("xml.svg", R"(<?xml version="1.0"?><svg width="20" height="20"></svg>)");
    p.write("bom.svg", "\xEF\xBB\xBF<svg width=\"20\" height=\"20\"></svg>");
    p.write("comment.svg", "<!-- made by hand --><svg width=\"20\" height=\"20\"></svg>");
    p.write("big.SVG", R"(<svg width="20" height="20"></svg>)");
    p.write("long.svg", "<svg " + std::string(600, ' ') + "width=\"20\"></svg>");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "image", "src": "ok.svg" }, { "type": "image", "src": "xml.svg" }, { "type": "image", "src": "bom.svg" },
        { "type": "image", "src": "comment.svg" }, { "type": "image", "src": "big.SVG" }, { "type": "image", "src": "long.svg" } ] })json");
    const auto lines = p.check();
    for(const auto& l : lines) MESSAGE(l);
    CHECK_FALSE(has(lines, "children[0]"));
    CHECK_FALSE(has(lines, "children[1]"));
    CHECK(has(lines, "children[2] (image): src: \"bom.svg\" is not shown: an SVG must begin with \"<svg\" or \"<?xml\""));
    CHECK(has(lines, "children[3] (image): src: \"comment.svg\" is not shown"));
    CHECK(has(lines, "children[4] (image): src: \"big.SVG\": an SVG is shown only when its name ends in \".svg\" in small letters"));
    CHECK(has(lines, "children[5] (image): src: \"long.svg\": its <svg ...> tag does not end within the first 512 bytes"));
}

TEST_CASE("check: what the runtime would silently ignore is found, with the place")
{
    Proj p;
    p.write("project.json", kProject);
    p.write("screens/p.json", R"json({ "name": "p", "popup": true, "children": [] })json");
    p.write("notes.txt", "not a picture");
    p.write("screens/a.json", R"json({ "name": "a", "bind": "temp", "children": [
        { "type": "gauge" },
        { "type": "label", "colour": "red", "text": "@nope", "style": { "bg_colour": "#fff" } },
        { "type": "label", "bind": "nope" },
        { "type": "label", "bind": { "colour": "temp", "text": { "tag": "nope2", "fmt": "%d" }, "visible": { "tag": "temp", "gt": { "tag": "nope3" } } } },
        { "type": "button", "on_click": [ { "action": "goto", "screen": "zzz" }, { "action": "fly" }, { "action": "popup", "screen": "a" },
                                          { "action": "set", "tag": "nope4", "valeu": 1 }, { "action": "script", "name": "nope5" },
                                          { "action": "language", "lang": "fr" }, { "action": "goto", "screen": "p", "anim": "spin" } ] },
        { "type": "image", "src": "assets/none.png", "style": { "bg_image": "../x.png" },
          "bind": { "src": { "tag": "temp", "map": { "0": "assets/gone.jpg", "default": "notes.txt" } } } },
        { "type": "trend", "group": "g", "tags": ["temp", "run"] },
        { "type": "trend", "group": "nogroup" },
        { "type": "recipe_table", "book": "nobook" },
        { "type": "alarm_list" },
        { "type": "panel", "children": [ { "type": "switch", "bind": "nope6" } ] },
        { "type": "label", "animate": [ { "preset": "blink", "when": "temp" }, "spin", { "prop": "x", "from": 0, "to": 9, "when": { "tag": "temp", "gt": 5 } },
                                        { "prop": "colour", "to": 1 }, { "preset": "wobble" }, { "prop": "y" }, { "prop": "opa", "to": 0, "time": 50, "speed": 2 },
                                        { "prop": "frames", "files": ["a.png"] }, { "preset": "pulse", "when": "nope7", "path": "bouncy" } ] } ] })json");
    const auto lines = p.check();
    auto expect = [&](const char* part) { CAPTURE(part); CHECK(has(lines, part)); };
    expect("screens/a.json: unknown key \"bind\"");
    expect("screens/a.json: children[0] (gauge): unknown widget type \"gauge\"");
    expect("children[1] (label): unknown key \"colour\"");
    expect("children[1] (label): text: \"@nope\" is not an id of \"texts\"");
    expect("children[1] (label): style: unknown style property \"bg_colour\"");
    expect("children[2] (label): bind: unknown tag \"nope\"");
    expect("children[3] (label): unknown bind \"colour\"");
    expect("bind.text: unknown tag \"nope2\"");
    expect("bind.text: unknown key \"fmt\"");
    expect("bind.visible.gt: unknown tag \"nope3\"");
    expect("on_click (goto): unknown screen \"zzz\"");
    expect("on_click: unknown action \"fly\"");
    expect("on_click (popup): screen \"a\" is not a popup");
    expect("on_click (set): unknown tag \"nope4\"");
    expect("on_click (set): unknown key \"valeu\"");
    expect("on_click (script): unknown script \"nope5\"");
    expect("on_click (language): \"fr\" is not a language");
    expect("on_click (goto): unknown anim \"spin\"");
    expect("children[5] (image): src: no file \"assets/none.png\"");
    expect("children[5] (image): style.bg_image: \"../x.png\" is outside the project folder");
    expect("children[5] (image): bind.src.map.0: no file \"assets/gone.jpg\"");
    expect("children[5] (image): bind.src.map.default: \"notes.txt\" is not a PNG, JPEG, BMP, GIF or SVG");
    expect("children[6] (trend): data log group \"g\" does not record \"run\"");
    expect("children[7] (trend): unknown data log group \"nogroup\"");
    expect("children[8] (recipe_table): unknown recipe book \"nobook\"");
    expect("children[9] (alarm_list): the project has no \"alarms\"");
    expect("children[10].children[0] (switch): bind: unknown tag \"nope6\"");
    expect("children[11] (label): animate: unknown prop \"colour\"");
    expect("children[11] (label): animate: unknown preset \"wobble\"");
    expect("children[11] (label): animate: \"y\" needs \"to\"");
    expect("children[11] (label): animate: unknown key \"speed\"");
    expect("children[11] (label): animate: 50 ms flashes faster than 3 times a second");
    expect("children[11] (label): animate: \"frames\" is for image widgets");
    expect("children[11] (label): animate: \"frames\" needs \"files\" with two pictures or more");
    expect("children[11] (label): animate.when: unknown tag \"nope7\"");
    expect("children[11] (label): animate: unknown path \"bouncy\"");
    expect("project.json: drivers[0] (sim): items: unknown tag \"ghost\"");
    expect("project.json: drivers[0] (sim): status_tag: unknown tag \"nobody\"");
    expect("project.json: drivers[0] (sim): unknown key \"status_tag\"");       // (a simulation has no connection to tell of)
    CHECK(lines.size() == 39);                                  // and nothing else
}

TEST_CASE("check: broken files and a broken project")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "nowhere", "tags": [ { "name": "t" }, { "name": "t" } ],
        "font": { "file": "assets/none.otf" },
        "screens": [ "screens/a.json", "screens/missing.json", "screens/b.json", "screens/c.json", 5 ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "label" )json");
    p.write("screens/b.json", R"json({ "name": "same", "children": {} })json");
    p.write("screens/c.json", R"json({ "name": "same" })json");
    const auto lines = p.check();
    CHECK(has(lines, "screens/a.json: JSON syntax error"));
    CHECK(has(lines, "screens/missing.json: cannot be read"));
    CHECK(has(lines, "screens/b.json: \"children\" is not an array"));
    CHECK(has(lines, "screens/c.json: screen name \"same\" is used twice"));
    CHECK(has(lines, "project.json: screens[4]: neither a file name nor a screen object"));
    CHECK(has(lines, "project.json: start_screen: unknown screen \"nowhere\""));
    CHECK(has(lines, "project.json: tags: tag \"t\" is defined twice"));
    CHECK(has(lines, "project.json: font: no file \"assets/none.otf\""));

    Proj q;
    q.write("project.json", "{ not json");
    CHECK(has(q.check(), "project.json: JSON syntax error"));
    Proj r;
    CHECK(has(r.check(), "project.json: cannot be read"));
    Proj e;
    e.write("project.json", "{}");
    CHECK(has(e.check(), "the project has no screens"));
}

TEST_CASE("check: the shipped projects and the skill's example have no problems" * doctest::test_suite("maintainability"))
{
    const fs::path root = hmltest::source_dir();
    for(const char* rel : { "projects/demo", "projects/lcd35", "projects/bottling", "projects/microgrid", "tools/skill/hml-screens/examples",
                            "projects/plc_check/s7", "projects/plc_check/enip", "projects/plc_check/slmp", "projects/plc_check/fins" }) {
        CAPTURE(rel);
        const auto problems = check_project((root / rel / "project.json").generic_string());
        for(const CheckProblem& p : problems) MESSAGE(p.line());
        CHECK(problems.empty());
    }
}

TEST_CASE("save_screenshot writes a PNG when the name ends in .png")
{
    hmltest::Runtime rt;
    json scr = json::parse(R"~({ "name": "s", "style": { "bg_color": "#ff0000" }, "children": [ { "type": "label", "text": "x" } ] })~");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    const hmltest::TempDir tmp("hml_check_test_shot");
    const fs::path file = tmp / "shot.PNG";
    REQUIRE(save_screenshot(hmltest::Lvgl::get().disp, file.generic_string()));
    std::ifstream f(file, std::ios::binary);
    unsigned char h[24] = {};
    f.read(reinterpret_cast<char*>(h), sizeof(h));
    const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    CHECK(std::equal(sig, sig + 8, h));
    const uint32_t w = static_cast<uint32_t>(h[16]) << 24 | h[17] << 16 | h[18] << 8 | h[19];
    const uint32_t ht = static_cast<uint32_t>(h[20]) << 24 | h[21] << 16 | h[22] << 8 | h[23];
    CHECK(w == static_cast<uint32_t>(lv_display_get_horizontal_resolution(hmltest::Lvgl::get().disp)));
    CHECK(ht == static_cast<uint32_t>(lv_display_get_vertical_resolution(hmltest::Lvgl::get().disp)));
    f.close();
}

TEST_CASE("data displays: one line of a value has no scrollbar, unless asked for")
{
    hmltest::Runtime rt;
    json scr = json::parse(R"~({ "name": "s", "children": [
        { "type": "numeric_display", "w": 160, "h": 64 },
        { "type": "text_display", "w": 160, "h": 64, "scrollbar": "auto" } ] })~");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("s", "none"));
    CHECK(lv_obj_get_scrollbar_mode(lv_obj_get_child(lv_screen_active(), 0)) == LV_SCROLLBAR_MODE_OFF);
    CHECK(lv_obj_get_scrollbar_mode(lv_obj_get_child(lv_screen_active(), 1)) == LV_SCROLLBAR_MODE_AUTO);
}

TEST_CASE("check: characters the font has no glyph for are named")
{
    hmltest::Runtime rt;
    const lv_font_t* f = LV_FONT_DEFAULT;                       // the built-in font: Latin letters and symbols
    CHECK(missing_glyphs(f, "Temperature 21.5 C") == "");
    CHECK(missing_glyphs(f, LV_SYMBOL_OK " ok") == "");
    CHECK(missing_glyphs(f, "温度 temp 温") == "温 度");        // each character once
    CHECK(missing_glyphs(f, "line 1\nline 2") == "");          // control characters are not glyphs

    json scr = json::parse(R"~({ "name": "s", "children": [
        { "type": "label", "text": "ok" },
        { "type": "label", "text": "圧力" },
        { "type": "label", "text": "隠", "hidden": true },
        { "type": "checkbox", "text": "自動" },
        { "type": "panel", "children": [ { "type": "button", "text": "停止" } ] } ] })~");
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("s", "none"));
    rt.advance(50);
    const auto lines = missing_glyphs_on(lv_screen_active());
    auto has_line = [&](const char* part) { return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; }); };
    CHECK(lines.size() == 3);
    CHECK(has_line("\"圧力\": no glyph for: 圧 力"));
    CHECK(has_line("\"自動\": no glyph for: 自 動"));
    CHECK(has_line("\"停止\": no glyph for: 停 止"));
    CHECK_FALSE(has_line("隠"));                                // what is hidden is not drawn
}

TEST_CASE("check: the runtime's tags (sys.) are noted with their place and looked up later")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "temp", "type": "float" } ],
        "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "label", "bind": { "text": "sys.datetime" } },
        { "type": "label", "bind": { "text": "sys.tme" } },
        { "type": "button", "on_click": { "action": "set", "tag": "sys.sound.mute", "value": true } } ] })json");
    std::vector<SysTagUse> uses;
    const auto problems = check_project((p.dir / "project.json").generic_string(), nullptr, &uses);
    CHECK(problems.empty());                                    // (not reported by the file check itself)
    REQUIRE(uses.size() == 3);
    CHECK(uses[1].tag == "sys.tme");
    CHECK(uses[1].file == "screens/a.json");
    CHECK(uses[1].where.find("children[1]") != std::string::npos);

    // what exists depends on the project: here no sound
    const auto unknown = unknown_sys_tags(uses, [](const std::string& t) { return t == "sys.datetime"; });
    REQUIRE(unknown.size() == 2);
    CHECK(unknown[0].line().find("unknown tag \"sys.tme\"") != std::string::npos);
    CHECK(unknown[0].line().rfind("screens/a.json: children[1]", 0) == 0);
    CHECK(unknown[1].line().find("sys.sound.mute") != std::string::npos);
}

TEST_CASE("check: a checkable button bound to a tag that also toggles it does nothing: reported")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "f", "type": "bool" } ], "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "checkable": true, "bind": { "checked": "f" }, "on_click": { "action": "toggle", "tag": "f" } },
        { "type": "button", "checkable": true, "bind": { "checked": "f" } },
        { "type": "button", "on_click": { "action": "toggle", "tag": "f" } } ] })json");
    const auto lines = p.check();
    REQUIRE(lines.size() == 1);
    CHECK(has(lines, "children[0] (button): on_click: toggles \"f\""));
}

TEST_CASE("check: an action list that sets a tag twice is no pulse - only the last value goes out; advice (#452 P8)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "go", "type": "bool" }, { "name": "sp", "type": "int" } ],
        "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "on_click": [ { "action": "set", "tag": "go", "value": true }, { "action": "set", "tag": "go", "value": false } ] },
        { "type": "button", "on_click": [ { "action": "set", "tag": "sp", "value": 42 }, { "action": "set", "tag": "go", "value": true } ] },
        { "type": "button", "on_click": [ { "action": "inc", "tag": "sp", "by": 1 }, { "action": "inc", "tag": "sp", "by": 1 } ] },
        { "type": "button", "on_press": { "action": "set", "tag": "go", "value": true }, "on_release": { "action": "set", "tag": "go", "value": false } },
        { "type": "label", "bind": "go" }, { "type": "label", "bind": "sp" } ] })json");
    // advice, not a problem: such a project runs (only the last value goes out) and a device installs it (as #443)
    std::vector<CheckProblem> advice;
    const auto problems = check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    CHECK(problems.empty());
    std::vector<std::string> a;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    REQUIRE(a.size() == 1);
    CHECK(has(a, "children[0] (button): on_click: \"go\" is set twice in one action list: only the last value is written"));
}

TEST_CASE("check: driver maps: a tag twice, an address twice, a text on a number, a bit for a number, a Modbus address out of range")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "temp", "type": "float" }, { "name": "run", "type": "bool" }, { "name": "name", "type": "string" }, { "name": "cnt", "type": "int" } ],
      "drivers": [
        { "type": "slmp", "host": "10.0.0.1", "map": [ { "tag": "temp", "addr": "D100", "dtype": "float" }, { "tag": "cnt", "addr": "d100" },
            { "tag": "name", "addr": "D200" }, { "tag": "temp", "addr": "D300" }, { "tag": "run", "addr": "M0", "dtype": "string" } ] },
        { "type": "modbus_tcp", "host": "10.0.0.2", "map": [ { "tag": "cnt", "area": "coil", "addr": 3 }, { "tag": "run", "area": "holding", "addr": 70000 },
            { "tag": "temp", "area": "holding", "addr": 65535, "dtype": "float" }, { "tag": "name", "area": "holding", "addr": "5" } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto lines = p.check();
    CHECK(has(lines, "drivers[0] (slmp): map[1]: address D100 is already in map[0]"));
    CHECK(has(lines, "map[2]: tag \"name\" is a string, the address holds a number"));
    CHECK(has(lines, "map[3]: tag \"temp\" is already in map[0]"));
    CHECK(has(lines, "map[4]: tag \"run\" is bool, the address holds a text"));
    CHECK(has(lines, "drivers[1] (modbus_tcp): map[0]: tag \"cnt\" is int, a coil is one bit"));
    CHECK(has(lines, "map[1]: addr 70000: a Modbus address"));
    CHECK(has(lines, "map[2]: addr 65535: a Modbus address"));                  // a float takes 65535 and 65536
    CHECK(has(lines, "map[3]: addr \"5\": a Modbus address"));
}

TEST_CASE("check: EtherNet/IP maps: the PLC says the type, so a text needs no dtype; a dtype that contradicts the tag is reported")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "name", "type": "string" }, { "name": "cnt", "type": "int" }, { "name": "lvl", "type": "float" }, { "name": "run", "type": "bool" },
                { "name": "other", "type": "string" }, { "name": "flag", "type": "bool" } ],
      "drivers": [
        { "type": "enip", "host": "10.0.0.1", "map": [ { "tag": "name", "addr": "Batch_Name" }, { "tag": "cnt", "addr": "Count" },
            { "tag": "lvl", "addr": "Tank_Level", "dtype": "real" }, { "tag": "run", "addr": "Flags.5" },
            { "tag": "other", "addr": "Other", "dtype": "dint" }, { "tag": "flag", "addr": "Run", "dtype": "string" } ] },
        { "type": "ethernet_ip", "host": "10.0.0.2", "map": [ { "tag": "cnt", "addr": "Speed", "dtype": "REAL" }, { "tag": "lvl", "addr": "COUNT" },
            { "tag": "name", "addr": "count" } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto lines = p.check();
    CHECK(has(lines, "drivers[0] (enip): map[4]: tag \"other\" is a string, \"dtype\": \"dint\" is a number"));
    CHECK(has(lines, "drivers[0] (enip): map[5]: tag \"flag\" is bool, the address holds a text"));
    CHECK(has(lines, "drivers[1] (ethernet_ip): map[0]: tag \"cnt\" is int, the address holds a real number"));
    CHECK(has(lines, "drivers[1] (ethernet_ip): map[2]: address COUNT is already in map[1]"));       // (Logix does not care about case)
    for(const std::string& l : lines) {
        CAPTURE(l);
        if(l.find("one tag, one device") != std::string::npos) continue;     // (name, cnt, lvl in both drivers: said, rightly)
        CHECK(l.find("(enip): map[0]") == std::string::npos);                // a STRING without dtype is fine
        CHECK(l.find("\"run\"") == std::string::npos);
        CHECK(l.find("\"lvl\"") == std::string::npos);
    }
}

TEST_CASE("check: values read from the PLC are not simulated or written by a script; a real number does not go into an int tag")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "temp", "type": "float" }, { "name": "count", "type": "int" }, { "name": "sp", "type": "int" }, { "name": "hum", "type": "int" }, { "name": "local", "type": "int" } ],
      "drivers": [ { "type": "slmp", "host": "10.0.0.1", "map": [
          { "tag": "temp", "addr": "D100", "dtype": "float", "access": "ro" }, { "tag": "count", "addr": "D200", "dtype": "int32", "access": "ro" },
          { "tag": "sp", "addr": "D102", "dtype": "float", "access": "rw" }, { "tag": "hum", "addr": "D111", "scale": 0.1, "access": "ro" } ] } ],
      "simulation": { "items": [ { "tag": "temp", "mode": "follow", "target": 200, "when": "x_off" }, { "tag": "local", "mode": "counter" } ] },
      "scripts": [ { "name": "calc", "trigger": "interval", "code": ["tag.count = tag.local + 1", "if tag.temp == 3 then tag.sp = 5 end", "tag.local = tag.count"] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto lines = p.check();
    CHECK(has(lines, "simulation: items[0]: \"temp\" is read from the device (drivers[0] (slmp): map[0])"));
    CHECK_FALSE(has(lines, "items[1]: \"local\""));
    CHECK(has(lines, "scripts[0] (calc): writes \"count\", which is read from the device"));
    CHECK_FALSE(has(lines, "writes \"temp\""));                   // (temp == 3 is a comparison)
    CHECK_FALSE(has(lines, "writes \"sp\""));                     // a setpoint (rw) may be written
    CHECK(has(lines, "map[2]: tag \"sp\" is int, the address holds a real number"));
    CHECK(has(lines, "map[3]: tag \"hum\" is int, \"scale\" / \"offset\" make a fraction"));
}

TEST_CASE("check: a float tag on a Modbus register read as a 16-bit integer is advised (round 6 H3)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "level", "type": "float" }, { "name": "sp", "type": "float" }, { "name": "real", "type": "float" },
                { "name": "tenths", "type": "float" }, { "name": "plain" }, { "name": "count", "type": "int" }, { "name": "run", "type": "float" },
                { "name": "run2", "type": "float" }, { "name": "run3", "type": "float" }, { "name": "odd", "type": "float" } ],
      "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "write_ranges": ["holding:0-99", "coil:0-9"], "map": [
          { "tag": "level", "addr": 0 }, { "tag": "sp", "addr": 2, "dtype": "int16" }, { "tag": "real", "addr": 4, "dtype": "float" },
          { "tag": "tenths", "addr": 6, "scale": 0.1 }, { "tag": "plain", "addr": 7 }, { "tag": "count", "addr": 8 },
          { "tag": "run", "area": "coil", "addr": 0 }, { "tag": "run2", "area": "DI", "addr": 1 }, { "tag": "run3", "area": "Coil", "addr": 2 },
          { "tag": "odd", "addr": 9, "dtype": 16 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    // advice, not a problem: the register may hold a whole number on purpose
    std::vector<CheckProblem> advice;
    CHECK_FALSE(has(p.check(), "is float, the register"));
    check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    std::vector<std::string> lines;
    for(const CheckProblem& x : advice) lines.push_back(x.line());
    CHECK(has(lines, "map[0]: tag \"level\" is float, the register is read as a 16-bit integer (no \"dtype\": uint16)"));
    CHECK(has(lines, "map[1]: tag \"sp\" is float, the register is read as a 16-bit integer (\"dtype\": int16)"));
    CHECK_FALSE(has(lines, "tag \"real\" is float"));          // a real number
    CHECK_FALSE(has(lines, "tag \"tenths\" is float"));        // a scale: the PLC holds tenths
    CHECK_FALSE(has(lines, "tag \"plain\" is float"));         // float only by default: an old project is not flooded
    CHECK_FALSE(has(lines, "tag \"count\" is"));
    CHECK_FALSE(has(lines, "tag \"run\" is float, the register"));   // (a coil: said otherwise)
    CHECK_FALSE(has(lines, "tag \"run2\" is float, the register")); // (DI, Coil: bits, as the driver reads the area)
    CHECK_FALSE(has(lines, "tag \"run3\" is float, the register"));
    CHECK(has(lines, "map[9]: tag \"odd\" is float, the register is read as a 16-bit integer (no \"dtype\": uint16)"));   // (a dtype not a text: uint16)
}

TEST_CASE("check: MQTT JSON messages: pointers, tags, topics")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "temp", "type": "float" }, { "name": "sp", "type": "int" } ],
      "drivers": [ { "type": "mqtt", "host": "b", "publish": [
          { "topic": "line/status", "fields": { "/oven/temp": "temp" }, "ts": "/ts" },
          { "topic": "x", "fields": { "oven/temp": "temp", "/y": "ghost" }, "ts": "ts" },
          { "fields": { "/a": "temp" } } ],
        "subscribe": [ { "topic": "cmd/#", "tag": "sp", "fields": { "/sp": "sp" } }, { "topic": "c", "fields": {} } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto lines = p.check();
    CHECK_FALSE(has(lines, "publish[0]"));
    CHECK(has(lines, "publish[1]: fields: \"oven/temp\" is not a JSON pointer"));
    CHECK(has(lines, "publish[1]: fields \"/y\": unknown tag \"ghost\""));
    CHECK(has(lines, "publish[1]: ts: \"ts\" is not a JSON pointer"));
    CHECK(has(lines, "publish[2]: a message needs a \"topic\""));
    CHECK(has(lines, "subscribe[0]: a message has \"fields\", not \"tag\""));
    CHECK(has(lines, "subscribe[0]: \"cmd/#\": wildcards"));
    CHECK(has(lines, "subscribe[1]: \"fields\" is {"));
}

TEST_CASE("check: system_access: the corner and the time; a project that leaves no way to the system settings")
{
    Proj p;
    const char* screen_plain = R"json({ "name": "a", "children": [ { "type": "button", "text": "x", "on_click": { "action": "back" } } ] })json";
    const char* screen_system = R"json({ "name": "a", "children": [ { "type": "button", "text": "x", "on_click": { "action": "system" } } ] })json";
    auto project = [&](const char* sa) {
        p.write("project.json", std::string(R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [])json") + sa + " }");
    };
    p.write("screens/a.json", screen_plain);
    project("");                                                  // the default: the corner is there
    CHECK_FALSE(has(p.check(), "system_access"));
    project(R"json(, "system_access": { "hold": "bottom_left", "hold_s": 5 })json");
    CHECK_FALSE(has(p.check(), "system_access"));
    project(R"json(, "system_access": { "hold": "centre", "hold_s": 30, "hold_ms": 1 })json");
    auto lines = p.check();
    CHECK(has(lines, "system_access: hold: \"centre\" is not"));
    CHECK(has(lines, "system_access: hold_s is 2..10"));
    CHECK(has(lines, "system_access: unknown key \"hold_ms\""));

    project(R"json(, "system_access": { "hold": "none" })json");
    CHECK(has(p.check(), "the system settings cannot be opened on the device"));
    p.write("screens/a.json", screen_system);                     // a button of the project opens them
    CHECK_FALSE(has(p.check(), "system_access"));
}

TEST_CASE("check: remote: a password in the project is not used; unknown keys")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [],
      "remote": { "enabled": true, "port": 70000, "password": "abcd1234", "veiw_only": true } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    auto lines = p.check();
    CHECK(has(lines, "remote: \"password\" is not used"));
    CHECK(has(lines, "remote: unknown key \"veiw_only\""));
    CHECK(has(lines, "remote: port"));
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [],
      "remote": { "enabled": true, "port": 5900, "view_only": true } })json");
    lines = p.check();
    CHECK_FALSE(has(lines, "remote"));
}

TEST_CASE("check: OPC UA server: security, certificate files, no password in the project")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [],
      "drivers": [ { "type": "opcua_server", "security": "maybe", "cert_file": "certs/s.der", "client_certs": ["certs/scada.der"], "password": "x" },
                   { "type": "opcua_server", "name": "open", "security": "none" } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto lines = p.check();
    CHECK(has(lines, "drivers[0] (opcua_server): security \"maybe\" is not one of sign_encrypt, sign, none"));
    CHECK(has(lines, "cert_file and key_file go together"));
    CHECK(has(lines, "cert_file: no file \"certs/s.der\""));
    CHECK(has(lines, "client_certs: no file \"certs/scada.der\""));
    CHECK(has(lines, "the password is in the project file"));
    CHECK_FALSE(has(lines, "drivers[1]"));                     // "none" is said at run time and in the designer
}

// (review 4, SEC6) writing without any security is asked for by name, and then it is one of the risky settings
TEST_CASE("check: OPC UA server: allow_insecure_write with security none is said" * doctest::test_suite("security"))
{
    Proj p;
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [],
      "drivers": [ { "type": "opcua_server", "security": "none", "allow_insecure_write": true },
                   { "type": "opcua", "security": "none", "allow_insecure_write": true },
                   { "type": "opcua_server", "name": "c", "security": "none", "allow_insecure_write": false },
                   { "type": "opcua_server", "name": "d", "allow_insecure_write": true, "client_certs": [] } ] })json");
    const auto lines = p.check();
    CHECK(has(lines, "drivers[0] (opcua_server): allow_insecure_write with \"security\": \"none\": anybody on the network can change the values"));
    CHECK(has(lines, "drivers[1] (opcua): allow_insecure_write"));
    CHECK_FALSE(has(lines, "drivers[2]"));
    CHECK_FALSE(has(lines, "drivers[3]"));                     // (with security the clients are known: nothing insecure)
}

TEST_CASE("check: system_language is ja or en, and ja wants a font file")
{
    Proj p;
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "button", "on_click": { "action": "system" } } ] })json");
    auto project = [&](const std::string& more) {
        p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ])json" + more + " }");
    };
    project("");
    CHECK_FALSE(has(p.check(), "system_language"));
    project(R"json(, "system_language": "en")json");
    CHECK_FALSE(has(p.check(), "system_language"));
    project(R"json(, "system_language": "fr")json");
    CHECK(has(p.check(), "\"en\", \"ja\", \"de\" or \"zh\""));
    project(R"json(, "system_language": "ja")json");
    CHECK(has(p.check(), "needs a font file"));
    project(R"json(, "system_language": "ja", "font": { "file": "assets/x.otf" })json");
    CHECK_FALSE(has(p.check(), "needs a font file"));
    project(R"json(, "system_language": "de")json");
    CHECK(has(p.check(), "\"de\" needs a font file"));
}

TEST_CASE("check: a level without users is said once; level_deny is not for a screen")
{
    Proj p;
    auto project = [&](const std::string& more) {
        p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ])json" + more + " }");
    };
    const std::string users = R"json(, "users": { "list": [ { "name": "admin", "level": 3, "pin": "0000" } ] })json";
    p.write("screens/a.json", R"json({ "name": "a", "level": 2, "children": [
        { "type": "button", "text": "x", "level": 1, "on_click": { "action": "system" } },
        { "type": "button", "text": "y", "level": 2, "level_deny": "hide" } ] })json");
    project("");
    std::vector<std::string> lines = p.check();
    CHECK(std::count_if(lines.begin(), lines.end(), [](const std::string& l) { return l.find("\"level\" does nothing") != std::string::npos; }) == 1);
    project(users);
    CHECK_FALSE(has(p.check(), "\"level\" does nothing"));
    CHECK_FALSE(has(p.check(), "level_deny"));                    // (on a widget: fine)

    p.write("screens/a.json", R"json({ "name": "a", "level": 2, "level_deny": "login", "children": [
        { "type": "button", "text": "x", "on_click": { "action": "system" } } ] })json");
    CHECK(has(p.check(), "\"level_deny\" is for widgets"));
}

TEST_CASE("check: locale is { date: ymd | dmy | mdy, decimal: . | , }")
{
    Proj p;
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "button", "on_click": { "action": "system" } } ] })json");
    auto project = [&](const std::string& more) {
        p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ])json" + more + " }");
    };
    project(R"json(, "locale": { "date": "dmy", "decimal": "," })json");
    CHECK_FALSE(has(p.check(), "locale"));
    project(R"json(, "locale": { "date": "german" })json");
    CHECK(has(p.check(), "locale: date \"german\" is not one of ymd, dmy, mdy"));
    project(R"json(, "locale": { "decimal": ";" })json");
    CHECK(has(p.check(), "decimal"));
    project(R"json(, "locale": { "time": "12h" })json");
    CHECK(has(p.check(), "unknown key \"time\""));
}

TEST_CASE("check: a goto to the system settings pages is not an unknown screen")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "main", "tags": [ { "name": "on", "type": "bool" } ],
        "drivers": [ { "type": "sim", "name": "plc" } ], "screens": [ "screens/main.json" ] })json");
    p.write("screens/main.json", R"json({ "name": "main", "children": [
        { "type": "button", "on_click": { "action": "goto", "screen": "__system" } },
        { "type": "button", "on_click": { "action": "goto", "screen": "__system_driver_plc" } },
        { "type": "button", "on_click": { "action": "goto", "screen": "__system_network" } },
        { "type": "button", "on_click": { "action": "goto", "screen": "__system_driver_nope" } },
        { "type": "button", "on_click": { "action": "popup", "screen": "__system_driver_plc" } } ] })json");
    const auto lines = p.check();
    CHECK_FALSE(has(lines, "unknown screen \"__system\""));
    CHECK_FALSE(has(lines, "(goto): unknown screen \"__system_driver_plc\""));
    CHECK_FALSE(has(lines, "unknown screen \"__system_network\""));
    CHECK(has(lines, "(goto): unknown screen \"__system_driver_nope\""));         // no such driver
    CHECK(has(lines, "(popup): unknown screen \"__system_driver_plc\""));         // a page is not a popup
}

TEST_CASE("check: recipe messages and level names: unknown keys, \"@ID\" that is not a text")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [],
        "texts": { "lv1": { "en": "Operator" }, "rw": { "en": "{name} written" } },
        "users": { "levels": ["@lv1", "@lv_nope", "Admin"] },
        "recipes": { "messages": { "written": "@rw", "saved": "@nope", "nonsense": "x" }, "books": [] } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto lines = p.check();
    CHECK(has(lines, "users.levels: [1]: \"@lv_nope\" is not an id"));
    CHECK_FALSE(has(lines, "[0]: \"@lv1\""));
    CHECK(has(lines, "recipes.messages: saved: \"@nope\" is not an id"));
    CHECK_FALSE(has(lines, "written: \"@rw\""));
    CHECK(has(lines, "recipes.messages: unknown key \"nonsense\""));
}

TEST_CASE("check: what a bug hunt found the runtime took silently")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "display": { "width": 480, "height": 320 }, "languages": ["en"],
      "tags": [ { "name": "n", "type": "int", "min": 0, "max": 100 }, { "name": "b", "type": "bool" }, { "name": "txt", "type": "string" } ],
      "texts": { "ok": { "en": "OK" } },
      "data_log": { "groups": [ { "name": "g", "tags": ["n"] } ] },
      "alarms": { "items": [ { "name": "a1", "tag": "n", "condition": "gt" }, { "name": "a2", "tag": "n", "condition": "weird" },
                             { "name": "a3", "tag": "txt", "condition": "lt", "value": 3 } ] },
      "recipes": { "books": [ { "name": "bk", "items": ["n"], "recipes": [ { "name": "r", "values": { "n": 500, "zz": 1 } }, { "name": "r", "values": { "n": "x" } } ] } ] },
      "scripts": [ { "name": "fast", "trigger": "interval", "interval_ms": 0, "code": "" }, { "name": "show", "trigger": "screen_show", "screen": "nowhere", "code": "" },
                   { "name": "out", "file": "../x.lua" } ],
      "simulation": { "items": [ { "tag": "n", "mode": "sine", "min": 10, "max": 0 }, { "tag": "txt", "mode": "ramp" }, { "tag": "n", "mode": "ramp", "period_ms": 0 } ] },
      "screen_saver": { "after_s": -5, "dim": true },
      "schedules": [ { "name": "old", "at": "2020-01-01 08:00", "do": { "action": "set", "tag": "b", "value": true } },
                     { "name": "none", "at": "08:00", "do": [], "catch_up": "yes" } ],
      "drivers": [ { "type": "mqtt", "host": "127.0.0.1", "port": 1883, "publish": [ "n" ] } ],
      "screens": [ "screens/a.json", "screens/big.json", "screens/f.json" ] })json");
    p.write("screens/f.json", R"json({ "name": "f", "children": [ { "type": "label", "text": "${t}" } ] })json");
    p.write("screens/big.json", R"json({ "name": "big", "popup": true, "w": 700, "h": 500, "children": [] })json");
    p.write("screens/a.json", R"json({ "name": "a", "template": "f", "template_args": { "t": "@nosuch" }, "children": [
      { "type": "label", "bind": { "text": { "tag": "n", "format": "%d of %d" } } },
      { "type": "label", "bind": { "text": { "tag": "n", "format": "%n" }, "visible": { "tag": "n", "gt": 1, "lt": 3 } } },
      { "type": "numeric_display", "bind": "n", "format": "%10000d" },
      { "type": "button", "on_click": [ { "action": "set", "tag": "n", "value": "abc" }, { "action": "set", "tag": "b", "value": "maybe" },
                                         { "action": "call", "fn": "no.such" }, { "action": "call", "fn": "data_log.sample", "arg": "nogroup" },
                                         { "action": "close", "screen": "a" }, { "action": "popup", "screen": "big", "set": { "n": "x" } } ] },
      { "type": "trend", "group": "g", "min": 10, "max": 0, "range_s": 10 },
      { "type": "numeric_display", "input": true, "bind": "n", "min": 0, "max": -5 },
      { "type": "bar_chart", "group": "g", "tag": "n", "bars": 100, "bucket_s": 5 },
      { "type": "alarm_list", "mode": "past", "order": "oldest", "columns": ["time", "who"] },
      { "type": "alarm_list", "columns": ["time", "severity", "equipment", "message", "state"] },
      { "type": "alarm_list", "mode": "history", "columns": ["equipment", "message"] },
      { "type": "alarm_summary", "sort": "name", "days": -3 },
      { "type": "log_view", "source": "data", "group": "g", "min_level": "fatal" } ] })json");
    const auto l = p.check();
    for(const auto& x : l) MESSAGE(x);
    for(const char* want : {
            "alarms.items[0] (a1): condition \"gt\" needs \"value\" or \"value_tag\"", "alarms.items[1] (a2): condition: \"weird\" is not",
            "alarms.items[2] (a3): condition \"lt\" on a text tag", "recipe \"r\": n: 500 is outside the tag's min .. max", "recipe \"r\": zz is not an item",
            "recipe \"r\" is there twice", "recipe \"r\": n: \"x\" is not a number", "scripts[0] (fast): interval_ms 0: 10 or more",
            "scripts[1] (show): screen_show: unknown screen \"nowhere\"", "scripts[2] (out): file: \"../x.lua\" is outside the project folder",
            "simulation: items[0]: min is above max", "simulation: items[1]: mode \"ramp\" writes numbers", "simulation: items[2]: period_ms: more than 0",
            "screen_saver: unknown key \"dim\"", "screen_saver: after_s -5: 0 or more", "schedules[0] (old): the date is past", "schedules[1] (none): \"do\" is empty",
            "schedules[1] (none): catch_up: true or false", "(mqtt): port 1883 is MQTT without TLS", "big.json: the popup (700 x 500) is larger than the display (480 x 320)",
            "template_args: t: \"@nosuch\" is not an id of \"texts\"", "bind.text.format: \"%d of %d\": more than one conversion", "bind.text.format: \"%n\"",
            "bind.visible: one condition only (2 given", "format: \"%10000d\": a width of 10000", "on_click (set): value: \"abc\" is not a number",
            "on_click (set): value: \"maybe\" is not true or false", "on_click (call): unknown fn \"no.such\"", "data_log.sample: unknown data log group \"nogroup\"",
            "on_click (close): \"a\" is a screen, not a popup", "on_click (popup): set.n: \"x\" is not a number", "(trend): max has to be above min", "(numeric_display): max has to be above min",
            "(trend): range_s 10: 60 or more", "(bar_chart): bars 100: 1 .. 48", "(bar_chart): bucket_s 5: 60 .. 86400", "(alarm_list): mode \"past\" is not one of current, history", "(alarm_list): order \"oldest\" is not one of newest, severity",
            "(alarm_list): columns: \"who\" is not one of time, severity, equipment, message, state", "(alarm_summary): sort \"name\" is not one of count, time", "(alarm_summary): days -3: 1 or more",
            "(log_view): min_level \"fatal\" is not one of info, warn, error" }) {
        CAPTURE(want);
        CHECK(has(l, want));
    }
    CHECK_FALSE(has(l, "columns: \"equipment\""));      // the runtime shows it (#560)
}

TEST_CASE("check: the limits of a trend - a value, inside min and max, the keys, the colour, the text id")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "n", "type": "float" } ], "languages": ["en"], "texts": { "hi": { "en": "High" } },
      "data_log": { "groups": [ { "name": "g", "trigger": "interval", "tags": ["n"] } ] }, "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "trend", "group": "g", "min": 0, "max": 10, "limits": [ { "value": 8, "label": "@hi", "color": "#ffc107" }, { "value": 12 }, { "label": "x" }, 5,
        { "value": 2, "colour": "red" }, { "value": 3, "color": "nocolour" }, { "value": 4, "label": "@nosuch" } ] },
      { "type": "trend", "group": "g", "limits": [ { "value": 500 } ] }, { "type": "trend", "group": "g", "limits": { "value": 5 } } ] })json");
    const auto l = p.check();
    for(const auto& x : l) MESSAGE(x);
    CHECK(has(l, "limits[1]: value 12 is not between min and max"));
    CHECK(has(l, "limits[2]: no \"value\""));
    CHECK(has(l, "limits[3]: no \"value\""));
    CHECK(has(l, "\"colour\""));
    CHECK(has(l, "limits[5].color: \"nocolour\" is not a colour"));
    CHECK(has(l, "limits[6].label: \"@nosuch\" is not an id"));
    CHECK(has(l, "limits is a list"));
    CHECK_FALSE(has(l, "limits[0]"));                   // (a good one; and 500 on a scale that adapts)
}

TEST_CASE("check: a tag name with a dot (or not a name) is reported")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "line1.speed", "type": "int" }, { "name": "2x", "type": "int" }, { "name": "ok_1", "type": "int" } ],
        "screens": [ { "name": "a", "children": [] } ] })json");
    const auto l = p.check();
    CHECK(has(l, "tag \"line1.speed\": a tag name is letters, digits and _ (a dot is for the runtime's sys. tags"));
    CHECK(has(l, "tag \"2x\": a tag name is letters, digits and _ (it starts with a letter or _)"));
    CHECK_FALSE(has(l, "ok_1"));
}

TEST_CASE("check: driver settings the runtime took silently")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "x", "type": "int" }, { "name": "st", "type": "int" } ],
      "drivers": [
        { "type": "modbus-tcp", "host": "h" },
        { "type": "modbus_tcp", "host": "h", "port": 70000, "poll_ms": 0, "unit_id": 300, "status_tag": "st", "password": "pw",
          "map": [ { "tag": "x", "address": 3, "access": "readonly" }, { "tag": "x", "addr": 4, "area": "inputs", "access": "rw" } ] },
        { "type": "modbus_tcp", "host": "h2", "map": [ { "tag": "x", "addr": 9 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto l = p.check();
    for(const auto& x : l) MESSAGE(x);
    for(const char* want : { "drivers[0] (modbus-tcp): unknown type \"modbus-tcp\"", "drivers[1] (modbus_tcp): port 70000", "poll_ms: more than 0 ms",
                             "unit_id 300: 0 .. 255", "a password in project.json", "status_tag \"st\" is int", "map[0]: unknown key \"address\"",
                             "map[0]: access \"readonly\" is not ro, rw or wo (it is taken as ro: the value is not written)", "map[0]: no \"addr\"",
                             "map[1]: area \"inputs\" is not one of holding, input, coil, discrete (it is taken as holding)",
                             "drivers[2] (modbus_tcp): map[0]: tag \"x\" is also in drivers[1] (modbus_tcp): map[0] - one tag, one device" }) {
        CAPTURE(want);
        CHECK(has(l, want));
    }
}

TEST_CASE("check: an address written as a text or true is advice - the runtime reads it as 0.9.1 did; a text that is no number is a problem (review 5, Z9)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "x", "type": "int" }, { "name": "y", "type": "int" } ],
      "drivers": [
        { "type": "modbus_tcp", "host": "h", "port": "502", "unit_id": "1", "map": [ { "tag": "x", "addr": 1, "unit_id": true } ] },
        { "type": "modbus_tcp", "host": "h2", "port": "five", "map": [ { "tag": "y", "addr": 2 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    std::vector<CheckProblem> advice;
    std::vector<std::string> l;
    for(const CheckProblem& x : check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice)) l.push_back(x.line());
    std::vector<std::string> a;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    CHECK(has(a, "drivers[0] (modbus_tcp): port \"502\" is a text: it is read as 502 - write it as a number"));
    CHECK(has(a, "unit_id \"1\" is a text: it is read as 1"));
    CHECK(has(a, "drivers[0] (modbus_tcp): map[0]: unit_id true is read as 1, as 0.9.1 did - write the number"));
    CHECK_FALSE(has(l, "drivers[0] (modbus_tcp): port \"502\": "));
    CHECK(has(l, "drivers[1] (modbus_tcp): port \"five\": 1 .. 65535 (a whole number) - the driver is not started"));
}

TEST_CASE("check: risky PLC settings - writable rows without write_ranges, allow_system_write (review 3 SAF-4)" * doctest::test_suite("safety"))
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "x", "type": "int" } ],
      "drivers": [
        { "type": "slmp", "host": "h", "map": [ { "tag": "x", "addr": "D100" } ] },
        { "type": "slmp", "host": "h2", "map": [ { "tag": "x", "addr": "D100", "access": "ro" } ] },
        { "type": "slmp", "host": "h3", "write_ranges": [ "D0-D999" ], "allow_system_write": true, "map": [ { "tag": "x", "addr": "D101" } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto l = p.check();
    CHECK(has(l, "drivers[0] (slmp): no write_ranges"));
    CHECK_FALSE(has(l, "drivers[1] (slmp): no write_ranges"));
    CHECK_FALSE(has(l, "drivers[2] (slmp): no write_ranges"));
    CHECK(has(l, "drivers[2] (slmp): allow_system_write"));
}

TEST_CASE("check: an alarm's unknown key and the values of its delays")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "v", "type": "float" } ],
      "alarms": { "items": [ { "name": "hi", "tag": "v", "condition": "gt", "value": 5, "delay": 1000, "deadband": -1 } ] } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto l = p.check();
    CHECK(has(l, "unknown key \"delay\""));
    CHECK(has(l, "alarms.items[0] (hi): deadband -1: 0 or more"));
}

TEST_CASE("check: the procedure of an alarm - pictures that are there, texts that are ids, steps and keys")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "v", "type": "float" } ],
      "languages": ["en"], "texts": { "valve": { "en": "Open valve V-3" } },
      "alarms": { "items": [
        { "name": "ok", "tag": "v", "procedure": { "steps": [ { "text": "@valve", "image": "assets/v3.png" }, "Call maintenance" ], "contact": "ext. 123" } },
        { "name": "bad", "tag": "v", "procedure": { "steps": [ { "text": "@nope", "image": "assets/none.png", "photo": "x" }, { "text": "" }, 5 ],
                                                    "contact": "@who", "phone": "1" } },
        { "name": "empty", "tag": "v", "procedure": { "contact": "x" } },
        { "name": "outside", "tag": "v", "procedure": { "steps": [ { "image": "../secret.png" } ] } } ] } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    fs::create_directories(p.dir / "assets");
    p.write("assets/v3.png", "(a picture)");
    const auto l = p.check();
    CHECK_FALSE(has(l, "(ok)"));
    for(const char* want : { "(bad): procedure.steps[0].text: \"@nope\" is not an id",
                             "(bad): procedure.steps[0].image: no file \"assets/none.png\"",
                             "(bad): procedure.steps[0]: unknown key \"photo\"",
                             "(bad): procedure.steps[1]: neither text nor image",
                             "(bad): procedure.steps[2]: a text, or { \"text\", \"image\" }",
                             "(bad): procedure.contact: \"@who\" is not an id",
                             "(bad): procedure: unknown key \"phone\"",
                             "(empty): procedure: needs \"steps\"",
                             "(outside): procedure.steps[0].image: \"../secret.png\" is outside the project folder" }) {
        CAPTURE(want);
        CHECK(has(l, want));
    }
}

TEST_CASE("check: misspelled keys of the sections and an unknown tag type (review 3 MD1 / FR3)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "titel": "x", "_note": "fine",
      "display": { "width": 800, "heigth": 480 }, "theme": { "dark": true, "primay": "#fff" },
      "tags": [ { "name": "x", "type": "int", "mni": 0 }, { "name": "y", "type": "double" }, { "name": "z", "type": "Integer", "comment": "ok" } ],
      "alarms": { "flood_cout": 5, "retention_days": 7, "items": [] },
      "data_log": { "groups": [ { "name": "g", "tags": [ "x" ], "intervall_ms": 1000 } ], "max_rows": 10000 },
      "users": { "levles": [], "list": [ { "name": "a", "level": 1, "pn": "1234" } ] },
      "operation_log": { "user_tg": "x" }, "system_log": { "level": "warn", "retention": 3 } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto l = p.check();
    for(const auto& x : l) MESSAGE(x);
    for(const char* want : { "unknown key \"titel\"", "display: unknown key \"heigth\"", "theme: unknown key \"primay\"", "tags[0] (x): unknown key \"mni\"",
                             "tags[1] (y): type \"double\" is not bool", "alarms: unknown key \"flood_cout\"", "data_log.groups[0]: unknown key \"intervall_ms\"",
                             "users: unknown key \"levles\"", "users.list[0]: unknown key \"pn\"", "operation_log: unknown key \"user_tg\"",
                             "system_log: unknown key \"retention\"" }) {
        CAPTURE(want);
        CHECK(has(l, want));
    }
    for(const char* not_want : { "_note", "tags[2]", "retention_days", "max_rows" }) {
        CAPTURE(not_want);
        CHECK_FALSE(has(l, not_want));
    }
}

TEST_CASE("check: Modbus is a PLC driver that writes - no write_ranges is said for it too; a range that is none (review 4 SEC18)" * doctest::test_suite("safety"))
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "x", "type": "int" }, { "name": "y", "type": "int" } ],
      "drivers": [
        { "type": "modbus_tcp", "name": "writes", "host": "h", "map": [ { "tag": "x", "area": "holding", "addr": 100 } ] },
        { "type": "modbus_rtu", "name": "coil", "device": "COM3", "map": [ { "tag": "x", "area": "coil", "addr": 1 } ] },
        { "type": "modbus_tcp", "name": "reads", "host": "h2", "map": [ { "tag": "x", "area": "input", "addr": 1 }, { "tag": "y", "area": "holding", "addr": 2, "access": "ro" } ] },
        { "type": "modbus_ascii", "name": "limited", "device": "COM4", "write_ranges": [ "holding:100-199", "coil:0-15", "D0-D99", "holding:5-1" ],
          "map": [ { "tag": "y", "area": "holding", "addr": 100 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const auto l = p.check();
    CHECK(has(l, "drivers[0] (writes): no write_ranges"));
    CHECK(has(l, "drivers[1] (coil): no write_ranges"));
    CHECK_FALSE(has(l, "drivers[2] (reads): no write_ranges"));
    CHECK_FALSE(has(l, "drivers[3] (limited): no write_ranges"));
    CHECK(has(l, "drivers[3] (limited): write_ranges: \"D0-D99\" is not a range like"));
    CHECK(has(l, "drivers[3] (limited): write_ranges: \"holding:5-1\" is not a range like"));
    CHECK_FALSE(has(l, "\"holding:100-199\" is not a range"));
    CHECK_FALSE(has(l, "\"coil:0-15\" is not a range"));
}

TEST_CASE("check: an action is known under every spelling the runtime runs it by - \"Script\" is a script (review 4 SEC11)" * doctest::test_suite("security"))
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "x", "type": "int" } ],
      "scripts": [ { "name": "s", "code": "tag.x = 1" } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "text": "a", "on_click": [ { "action": "Script", "name": "s" }, { "action": "SET", "tag": "x", "value": 1 }, { "action": "Script", "name": "nope" },
                                                       { "action": "Set", "tag": "nope", "value": 1 }, { "action": "Scrypt" } ] } ] })json");
    const auto l = p.check();
    CHECK_FALSE(has(l, "unknown action \"script\""));
    CHECK_FALSE(has(l, "unknown action \"Script\""));
    CHECK_FALSE(has(l, "unknown action \"set\""));
    CHECK(has(l, "unknown script \"nope\""));                    // ... and checked as what it is
    CHECK(has(l, "nope"));
    CHECK(has(l, "unknown action \"scrypt\""));
}

// A screen that works and is slow to open on a small device is said, not refused (issue 424): from about 2 s on a
// Raspberry Pi 4, counted from what was measured there - 0.1 ms a widget, 0.5 ms a data display, a text field, a meter.
TEST_CASE("check: a screen a Raspberry Pi 4 needs more than 2 s to open is said - and still checked" * doctest::test_suite("performance efficiency"))
{
    auto many = [](const std::string& widget, int n) {
        std::string s = "{ \"type\": \"panel\", \"children\": [";
        for(int i = 0; i < n; i++) s += (i ? "," : "") + widget;
        return s + "] }";
    };
    auto screen = [](const std::string& a, const std::string& b) { return "{ \"name\": \"a\", \"children\": [ " + a + ", " + b + " ] }"; };
    const std::string label = "{\"type\":\"label\",\"text\":\"a\"}", field = "{\"type\":\"numeric_display\",\"bind\":\"x\"}", meter = "{\"type\":\"meter\",\"bind\":\"x\"}";
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "x", "type": "float" } ] })json");
    // 9900 labels: about 1 s there - nothing to say
    p.write("screens/a.json", screen(many(label, 9900), label));
    CHECK_FALSE(has(p.check(), "Raspberry Pi 4"));
    // 3900 data displays: just under
    p.write("screens/a.json", screen(many(field, 3900), label));
    CHECK_FALSE(has(p.check(), "Raspberry Pi 4"));
    // 4100: said, with the numbers - and a mistake on the same screen is still found
    p.write("screens/a.json", screen(many(field, 4100), "{\"type\":\"label\",\"txt\":\"typo\"}"));
    auto l = p.check();
    CHECK(has(l, "screens/a.json: the screen has 4102 widgets, 4100 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.1 s to open it"));
    CHECK(has(l, "txt"));
    // meters count the same; labels add their part
    p.write("screens/a.json", screen(many(meter, 3000), many(label, 6000)));
    l = p.check();
    CHECK(has(l, "the screen has 9002 widgets, 3000 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.1 s to open it"));
}

TEST_CASE("check: held_feedback of a held button - an unknown tag, a widget that is no held button, a project without alarms (issue #452)")
{
    Proj p;
    const char* screen = R"json({ "name": "a", "children": [
      { "type": "button", "held_feedback": "fb", "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
      { "type": "button", "held_feedback": "nope", "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
      { "type": "button", "held_feedback": "fb", "on_click": { "action": "toggle", "tag": "cmd" } },
      { "type": "button", "held_feedback": { "tag": "fb", "after_ms": -1, "enabled": "yes", "dealy": 1 },
        "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
      { "type": "button", "held_feedback": { "after_ms": 100 }, "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
      { "type": "button", "held_feedback": 3, "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } },
      { "type": "button", "held_feedback": false, "on_click": { "action": "toggle", "tag": "cmd" } } ] })json";
    p.write("screens/a.json", screen);
    const std::string tags = R"("tags": [ { "name": "cmd", "type": "bool" }, { "name": "fb", "type": "bool" } ])";
    p.write("project.json", R"({ "start_screen": "a", "screens": [ "screens/a.json" ], )" + tags + R"(, "alarms": { "items": [] } })");
    std::vector<std::string> l = p.check();
    CHECK_FALSE(has(l, "children[0] (button)"));
    CHECK(has(l, "children[1] (button): held_feedback: unknown tag \"nope\""));
    CHECK(has(l, "children[2] (button): held_feedback: the widget is not a held button (it needs on_press and on_release): nothing is checked"));
    CHECK(has(l, "children[3] (button): held_feedback: unknown key \"dealy\" (ignored by the runtime)"));
    CHECK(has(l, "children[3] (button): held_feedback: after_ms -1: 0 .. 3600000"));
    CHECK(has(l, "children[3] (button): held_feedback: \"enabled\" is true or false"));
    CHECK(has(l, "children[4] (button): held_feedback: no \"tag\""));
    CHECK(has(l, "children[5] (button): held_feedback: a tag, or { \"tag\", \"after_ms\", \"enabled\" } (false: off)"));
    CHECK_FALSE(has(l, "children[6] (button)"));                 // false: off - nothing to say
    // without "alarms": advice, the check passes
    p.write("project.json", R"({ "start_screen": "a", "screens": [ "screens/a.json" ], )" + tags + " }");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "button", "held_feedback": "fb", "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } } ] })json");
    std::vector<CheckProblem> advice;
    const auto problems = check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    std::vector<std::string> a;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    for(const CheckProblem& x : problems) MESSAGE(x.line());
    CHECK(problems.empty());
    CHECK(has(a, "held_feedback: the project has no \"alarms\": the alarm \"ON while nobody holds the button\" cannot be raised"));
}

TEST_CASE("check: held_feedback with a template parameter is advice - the runtime does not check it (issue #452)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/t.json", "screens/a.json" ],
      "tags": [ { "name": "cmd", "type": "bool" }, { "name": "fb", "type": "bool" } ], "alarms": { "items": [] } })json");
    p.write("screens/t.json", R"json({ "name": "t", "children": [
      { "type": "button", "held_feedback": "${fb}", "on_press": { "action": "set", "tag": "cmd", "value": true }, "on_release": { "action": "set", "tag": "cmd", "value": false } } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "template": "t", "template_args": { "fb": "fb" }, "children": [] })json");
    std::vector<CheckProblem> advice;
    const auto problems = check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    std::vector<std::string> a, l;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    for(const CheckProblem& x : problems) l.push_back(x.line());
    CHECK_FALSE(has(l, "held_feedback"));
    CHECK(has(a, "held_feedback: not checked: held_feedback with a template parameter (\"${fb}\") - name the tag itself"));
}

namespace {
// The problems and the advice of a project, as lines.
struct Said { std::vector<std::string> problems, advice; };
Said check_both(const Proj& p)
{
    Said s;
    std::vector<CheckProblem> advice;
    for(const CheckProblem& x : check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice)) s.problems.push_back(x.line());
    for(const CheckProblem& x : advice) s.advice.push_back(x.line());
    for(const auto& l : s.problems) MESSAGE("problem: " << l);
    for(const auto& l : s.advice) MESSAGE("advice: " << l);
    return s;
}
const char* kUsers = R"("users": { "list": [ { "name": "admin", "level": 3, "pin": "9999" } ] })";
} // namespace

// #483: one tag, one device. A tag read by two drivers, read by one and written by another, subscribed by MQTT and in a PLC's
// map, in two rows of one table: a problem (the project is not installed). An MQTT publish of a PLC tag is fine.
TEST_CASE("check: one tag, one device - two drivers, a reader and a writer, an MQTT subscribe and a PLC row, two rows of one map are problems; a publish is not")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "two", "type": "int" }, { "name": "rw", "type": "int" }, { "name": "cmd", "type": "int" }, { "name": "dup", "type": "int" },
                { "name": "pub", "type": "int" }, { "name": "own", "type": "int" }, { "name": "sub2", "type": "int" }, { "name": "off", "type": "int" } ],
      "drivers": [
        { "type": "modbus_tcp", "name": "A", "host": "h", "write_ranges": ["holding:0-99"], "map": [ { "tag": "two", "addr": 1 }, { "tag": "rw", "addr": 2, "access": "ro" },
            { "tag": "dup", "addr": 3 }, { "tag": "dup", "addr": 4 }, { "tag": "pub", "addr": 5 }, { "tag": "own", "addr": 6 } ] },
        { "type": "slmp", "name": "B", "host": "h", "write_ranges": ["D0-D99"], "map": [ { "tag": "two", "addr": "D1", "access": "ro" }, { "tag": "rw", "addr": "D2", "access": "wo" },
            { "tag": "cmd", "addr": "D3" } ] },
        { "type": "mqtt", "name": "mq", "host": "b", "tls": false, "subscribe": [ { "tag": "cmd", "topic": "c" }, { "topic": "m", "fields": { "/a": "sub2" } } ],
          "publish": [ { "tag": "pub", "topic": "p" }, "own" ] },
        { "type": "mqtt", "name": "mq2", "host": "b", "tls": false, "subscribe": [ "sub2" ] },
        { "type": "fins", "name": "C", "enabled": false, "host": "h", "write_ranges": ["DM0-DM99"], "map": [ { "tag": "off", "addr": "DM1" } ] },
        { "type": "s7", "name": "D", "host": "h", "write_ranges": ["DB1.DBW0-DB1.DBW99"], "map": [ { "tag": "off", "addr": "DB1.DBW0" } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const Said s = check_both(p);
    for(const auto& x : s.problems) MESSAGE("problem: " << x);
    for(const char* want : {
            "drivers[1] (B): map[0]: tag \"two\" is also in drivers[0] (A): map[0] - one tag, one device: give each its own tag (a transfer or a script copies a value from one to the other)",
            "drivers[1] (B): map[1]: tag \"rw\" is also in drivers[0] (A): map[1] - one tag, one device",
            "drivers[2] (mq): subscribe[0]: tag \"cmd\" is also in drivers[1] (B): map[2] - one tag, one device",
            "drivers[0] (A): map[3]: tag \"dup\" is already in map[2] (one tag, one row: give the other row its own tag)",
            "drivers[3] (mq2): subscribe[0]: tag \"sub2\" is also in drivers[2] (mq): subscribe[1] - one tag, one device",
            "drivers[5] (D): map[0]: tag \"off\" is also in drivers[4] (C): map[0] - one tag, one device" }) {   // (C is switched off: System > Driver switches it on)
        CAPTURE(want);
        CHECK(has(s.problems, want));
    }
    CHECK_FALSE(has(s.problems, "\"pub\""));                     // a PLC tag published to MQTT: fine
    CHECK_FALSE(has(s.problems, "\"own\""));
    CHECK(std::count_if(s.problems.begin(), s.problems.end(), [](const std::string& l) { return l.find("one tag, one") != std::string::npos; }) == 6);
}

TEST_CASE("check: an access of a map row it does not know is a problem - read only now; \"RW\" is advice (issue #452)" * doctest::test_suite("safety"))
{
    Proj p;
    p.write("project.json", std::string(R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" }, { "name": "c", "type": "int" }, { "name": "d", "type": "int" } ],
      "drivers": [
        { "type": "slmp", "host": "h", "write_ranges": [ "D0-D99" ],
          "map": [ { "tag": "a", "addr": "D1", "access": "r0" }, { "tag": "b", "addr": "D2", "access": "RW" }, { "tag": "c", "addr": "D3", "access": "read" },
                   { "tag": "d", "addr": "D4", "access": 1 } ] },
        { "type": "opcua_server", "security": "none", "tags": [ { "tag": "a", "access": "writeonly" }, { "tag": "b", "access": "ro" } ] } ], )json") + kUsers + " }");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const Said s = check_both(p);
    CHECK(has(s.problems, "drivers[0] (slmp): map[0]: access \"r0\" is not ro, rw or wo (it is taken as ro: the value is not written)"));
    CHECK(has(s.problems, "drivers[0] (slmp): map[2]: access \"read\" is not ro, rw or wo"));
    CHECK(has(s.problems, "drivers[0] (slmp): map[3]: access 1 is not ro, rw or wo"));
    CHECK(has(s.problems, "drivers[1] (opcua_server): tags[0]: access \"writeonly\" is not ro, rw or wo"));
    CHECK_FALSE(has(s.problems, "map[1]"));
    CHECK_FALSE(has(s.problems, "tags[1]"));
    CHECK(has(s.advice, "drivers[0] (slmp): map[1]: access \"RW\": write it in small letters (\"rw\")"));
}

TEST_CASE("check: a corner of system_access it does not know is a problem - no corner opens the settings now; a capital is advice (issue #452)" * doctest::test_suite("safety"))
{
    Proj p;
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [], "system_access": { "hold": "middle" } })json");
    Said s = check_both(p);
    CHECK(has(s.problems, "system_access: hold: \"middle\" is not top_left, top_right, bottom_left, bottom_right or none (it is taken as none: no corner opens the system settings)"));
    CHECK(has(s.problems, "the system settings cannot be opened on the device"));       // (as with "none")
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [], "system_access": { "hold": "Bottom_Left" } })json");
    s = check_both(p);
    CHECK_FALSE(has(s.problems, "system_access"));
    CHECK(has(s.advice, "system_access: hold: \"Bottom_Left\": write it in small letters (\"bottom_left\")"));
    // not a text (false, 0): none too, and said (it fell back to the top left corner without a word - #452 P10)
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [], "system_access": { "hold": false } })json");
    s = check_both(p);
    CHECK(has(s.problems, "system_access: hold: false is not top_left, top_right, bottom_left, bottom_right or none (it is taken as none: no corner opens the system settings)"));
    // "system_access" itself not an object ("none", false, null, []): no corner - and --check says so (#452 Q2-4: the
    // device opened the top left corner without a word)
    for(const char* not_an_object : { "\"none\"", "false", "null", "[]" }) {
        CAPTURE(not_an_object);
        p.write("project.json", std::string(R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [], "system_access": )json") + not_an_object + " }");
        s = check_both(p);
        CHECK(has(s.problems, std::string("system_access: \"system_access\" is ") + json::parse(not_an_object).dump() +
                              ", not an object such as { \"hold\": \"top_left\", \"hold_s\": 3 }: it is taken as \"hold\": \"none\" (no corner opens the system settings)"));
        CHECK(has(s.problems, "the system settings cannot be opened on the device"));   // (as with "hold": "none")
    }
}

TEST_CASE("check: a project with a PLC and without users is advised to add them (issue #452)" * doctest::test_suite("security"))
{
    Proj p;
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    auto project = [&](const std::string& drivers, const std::string& more) {
        p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "x", "type": "int" } ], "drivers": [ )json" + drivers + " ]" + more + " }");
    };
    const std::string plc = R"json({ "type": "slmp", "host": "h", "write_ranges": [ "D0-D99" ], "map": [ { "tag": "x", "addr": "D1" } ] })json";
    project(plc, "");
    Said s = check_both(p);
    CHECK(s.problems.empty());
    CHECK(has(s.advice, "users: the project talks to a PLC and has no \"users\": without users anybody who holds the top_left corner for 3 s opens the system settings"));
    project(plc, R"(, "system_access": { "hold": "bottom_right", "hold_s": 5 })");
    CHECK(has(check_both(p).advice, "holds the bottom_right corner for 5 s"));
    project(plc, std::string(", ") + kUsers);
    CHECK_FALSE(has(check_both(p).advice, "has no \"users\""));
    project(R"json({ "type": "sim", "items": [ { "tag": "x" } ] }, { "type": "mqtt", "host": "b", "publish": [ "x" ] })json", "");      // (no PLC)
    CHECK_FALSE(has(check_both(p).advice, "has no \"users\""));
    project(std::string(plc.substr(0, plc.size() - 1)) + R"(, "enabled": false })", "");                                       // (switched off)
    CHECK_FALSE(has(check_both(p).advice, "has no \"users\""));
}

TEST_CASE("check: call - the internal functions are a problem; lang.set, user.login, user.logout are advice to use the action (issue #452)")
{
    Proj p;
    p.write("project.json", std::string(R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [], "languages": [ "en", "ja" ], )json") + kUsers + " }");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "button", "on_click": { "action": "call", "fn": "user.key", "arg": "1" } },
      { "type": "button", "on_click": { "action": "call", "fn": "user.select", "arg": "1" } },
      { "type": "button", "on_click": { "action": "call", "fn": "user.cancel" } },
      { "type": "button", "on_click": { "action": "call", "fn": "system.refresh", "arg": "network" } },
      { "type": "button", "on_click": { "action": "call", "fn": "system.leave", "arg": "network" } },
      { "type": "button", "on_click": { "action": "call", "fn": "lang.set", "arg": "ja" } },
      { "type": "button", "on_click": { "action": "call", "fn": "user.login" } },
      { "type": "button", "on_click": { "action": "call", "fn": "user.logout" } },
      { "type": "button", "on_click": { "action": "call", "fn": "system.apply", "arg": "network" } },
      { "type": "button", "on_click": { "action": "call", "fn": "alarm.ack_all" } } ] })json");
    const Said s = check_both(p);
    int i = 0;
    for(const char* fn : { "user.key", "user.select", "user.cancel", "system.refresh", "system.leave" }) {
        CAPTURE(fn);
        CHECK(has(s.problems, "children[" + std::to_string(i++) + "] (button): on_click (call): " + fn + " is an internal function: a project cannot use it"));
    }
    CHECK(has(s.advice, "children[5] (button): on_click (call): lang.set is the same as the action { \"action\": \"language\", \"lang\": ... }: use the action"));
    CHECK(has(s.advice, "children[6] (button): on_click (call): user.login is the same as the action { \"action\": \"login\" }: use the action"));
    CHECK(has(s.advice, "children[7] (button): on_click (call): user.logout is the same as the action { \"action\": \"logout\" }: use the action"));
    CHECK(s.problems.size() == 5);
    CHECK_FALSE(has(s.advice, "children[8]"));
    CHECK_FALSE(has(s.advice, "children[9]"));
}

TEST_CASE("check: a textarea on a tag of a PLC is advised to be a data display with input - not one on a tag of the HMI (issue #452)")
{
    Proj p;
    p.write("project.json", std::string(R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "lot", "type": "string" }, { "name": "note", "type": "string" }, { "name": "pub", "type": "string" }, { "name": "rd", "type": "string" } ],
      "drivers": [ { "type": "slmp", "host": "h", "write_ranges": [ "D0-D99" ], "map": [ { "tag": "lot", "addr": "D10", "dtype": "string", "length": 10 },
                                                                                       { "tag": "rd", "addr": "D30", "dtype": "string", "length": 10 } ] },
                   { "type": "mqtt", "host": "b", "publish": [ "pub" ] } ], )json") + kUsers + " }");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "textarea", "bind": "lot" },
      { "type": "textarea", "bind": { "text": { "tag": "lot" } } },
      { "type": "textarea", "bind": "note" },
      { "type": "textarea", "bind": "pub" },
      { "type": "text_display", "input": true, "bind": "lot" },
      { "type": "textarea", "bind": { "text": { "tag": "lot", "two_way": false } } },
      { "type": "textarea", "bind": { "text": { "tag": "rd" } } } ] })json");
    const Said s = check_both(p);
    CHECK(s.problems.empty());
    CHECK(has(s.advice, "children[0] (textarea): textarea on \"lot\", a tag of a PLC: use a data display with \"input\": true: a textarea writes the tag at every change"));
    CHECK(has(s.advice, "children[1] (textarea): textarea on \"lot\""));
    for(const char* none : { "children[2]", "children[3]", "children[4]", "children[5]" }) { CAPTURE(none); CHECK_FALSE(has(s.advice, none)); }
    CHECK(has(s.advice, "children[6] (textarea): textarea on \"rd\""));
}

// ---- the table of keys (issue #452, U1): ONE check of range, whole number and values, from the designer's schema.js
TEST_CASE("check: a number the runtime takes the nearest of is advice that names it (the table's ranges; #452 D3, D6)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "n", "type": "int" }, { "name": "s", "type": "string" } ],
      "alarms": { "commit_s": 0, "flood_minutes": 5000, "items": [ { "name": "hi", "tag": "n", "delay_ms": 7200000 } ] },
      "data_log": { "commit_s": 90, "groups": [ { "name": "fast", "tags": ["n"], "interval_ms": 50 }, { "name": "chg", "tags": ["n"], "trigger": "change", "interval_ms": 50 } ] },
      "recipes": { "verify_ms": 70000, "books": [] },
      "scripts": [ { "name": "slow", "trigger": "tag", "tags": ["n"], "interval_ms": 5, "code": "" } ],
      "mail": { "host": "smtp.example.com", "from": "a@example.com", "to": "b@example.com", "queue": 1000, "retries": -1, "timeout_ms": 50, "alarms": { "min_interval_s": 100000 } },
      "uploads": [ { "name": "u", "url": "https://files.example.com/x/", "logs": ["alarms"], "keep": 0, "retry_s": 1.5 } ],
      "scanner": { "tag": "s", "gap_ms": 2, "min_length": 2000 },
      "drivers": [ { "type": "mqtt", "host": "127.0.0.1", "publish": [ { "tag": "n", "mode": "interval", "interval_ms": 50, "qos": 2 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const Said s = check_both(p);
    for(const auto& x : s.problems) MESSAGE("problem: " << x);
    for(const auto& x : s.advice) MESSAGE("advice: " << x);
    for(const char* want : {
            "alarms: commit_s 0: 1 .. 60 (a whole number) - the device uses 1", "alarms: flood_minutes 5000: 1 .. 1440 (a whole number) - the device uses 1440",
            "alarms.items[0] (hi): delay_ms 7200000: 0 .. 3600000 - the device uses 3600000", "data_log: commit_s 90: 1 .. 60 (a whole number) - the device uses 60",
            "data_log.groups[0] (fast): interval_ms 50: 100 or more - the device uses 100", "recipes: verify_ms 70000: 0 .. 60000 - the device uses 60000",
            "mail: queue 1000: 1 .. 500 (a whole number) - the device uses 500", "mail: retries -1: 0 .. 100 (a whole number) - the device uses 0",
            "mail: timeout_ms 50: 1000 .. 120000 (a whole number) - the device uses 1000", "mail: alarms: min_interval_s 100000: 0 .. 86400 (a whole number) - the device uses 86400",
            "uploads[0] (u): keep 0: 1 .. 500 (a whole number) - the device uses 1", "uploads[0] (u): retry_s 1.5: 5 .. 86400 (a whole number) - the device uses 5",
            "scanner: gap_ms 2: 5 .. 1000 (a whole number) - the device uses 5", "scanner: min_length 2000: 1 .. 1000 (a whole number) - the device uses 1000",
            "publish[0]: interval_ms 50: 100 .. 86400000 - the device uses 100", "publish[0]: qos 2: 0 .. 1 (a whole number) - the device uses 1" }) {
        CAPTURE(want);
        CHECK(has(s.advice, want));
        CHECK_FALSE(has(s.problems, want));
    }
    CHECK_FALSE(has(s.advice, "data_log.groups[1]"));             // (a group "on change": interval_ms is the least time between two samples)
    CHECK_FALSE(has(s.advice, "scripts[0]"));                      // (a script that is not run by the clock: its interval_ms is not read)
    CHECK_FALSE(has(s.problems, "scripts[0]"));
    CHECK(s.problems.empty());                                     // (the device takes all of it: the project is still installed)
    // what --check refused before the table stays a problem: a scanner's gap below 1, a delay below 0, a script's interval
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "n", "type": "int" } ],
      "alarms": { "items": [ { "name": "hi", "tag": "n", "delay_ms": -1, "deadband": "x" } ] }, "scanner": { "gap_ms": 0 },
      "scripts": [ { "name": "fast", "trigger": "interval", "interval_ms": 5, "code": "" } ], "sound": { "volume": 120, "gpio": 3.5 } })json");
    const Said t = check_both(p);
    for(const char* want : { "alarms.items[0] (hi): delay_ms -1: 0 or more", "alarms.items[0] (hi): deadband \"x\" is not a number (0 or more)", "scanner: gap_ms 0: 1 or more",
                             "scripts[0] (fast): interval_ms 5: 10 or more", "sound: volume 120: 0 .. 100", "sound: gpio 3.5: 0 .. 511 (a whole number)" }) {
        CAPTURE(want);
        CHECK(has(t.problems, want));
    }
}

TEST_CASE("check: pivot_x / pivot_y - a number or a percent; too far is advice; on a widget that neither turns nor grows, advice (#487)")
{
    Proj p;
    const char* env = std::getenv("HML_TEST_SOURCE_DIR");
    fs::copy_file(fs::u8path(std::string(env && *env ? env : HML_TEST_SOURCE_DIR) + "/tests/assets/images/pic.png"), p.dir / "pic.png");
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "image", "src": "pic.png", "rotation": 45, "pivot_x": "50%", "pivot_y": 29 },
        { "type": "label", "text": "a", "pivot_x": -3.5, "pivot_y": "+12.5%", "animate": "spin" },
        { "type": "panel", "pivot_y": 0, "animate": { "prop": "zoom", "to": 1.5 } },
        { "type": "label", "text": "b", "pivot_x": "50", "pivot_y": true, "animate": { "prop": "rotation", "to": 90 } },
        { "type": "label", "text": "c", "pivot_x": 20000, "pivot_y": "-1500%", "animate": { "preset": "spin" } },
        { "type": "image", "src": "pic.png", "pivot_x": 0, "animate": { "prop": "opa", "to": 0, "time": 500 } } ] })json");
    const Said s = check_both(p);
    auto at = [](const std::vector<std::string>& l, const char* where) { int n = 0; for(const auto& x : l) if(x.find(where) != std::string::npos && x.find("pivot") != std::string::npos) n++; return n; };
    for(const char* fine : { "children[0] ", "children[1] ", "children[2] " }) { CAPTURE(fine); CHECK(at(s.problems, fine) + at(s.advice, fine) == 0); }
    CHECK(has(s.problems, "children[3] (label): pivot_x: a number (px) or a percent (\"50%\") - the centre is used"));
    CHECK(has(s.problems, "children[3] (label): pivot_y: a number (px) or a percent"));
    CHECK(has(s.advice, "children[4] (label): pivot_x 20000 is outside -10000 .. 10000 px - the device uses 10000 px"));
    CHECK(has(s.advice, "children[4] (label): pivot_y \"-1500%\" is outside -1000 .. 1000 % - the device uses -1000 %"));
    CHECK(has(s.advice, "children[5] (image): pivot_x / pivot_y: the widget neither turns nor grows"));
    CHECK(s.problems.size() == 2);
}

TEST_CASE("check: another name or another case of a value the runtime takes is advice naming the official one (#452 D7, D8, D10)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "h", "type": "int" }, { "name": "i", "type": "int" }, { "name": "d", "type": "bool" }, { "name": "r", "type": "int" }, { "name": "sw", "type": "float" },
                { "name": "o", "type": "int" } ],
      "schedules": [ { "name": "every", "at": "08:00", "days": "all", "do": { "action": "set", "tag": "h", "value": 1 } },
                     { "name": "fri", "at": "09:00", "days": ["Mon", "fri"], "do": { "action": "set", "tag": "h", "value": 2 } } ],
      "simulation": { "items": [ { "tag": "sw", "mode": "sawtooth" }, { "tag": "sw", "mode": "Sine" } ] },
      "drivers": [
        { "type": "modbus_tcp", "host": "h", "write_ranges": ["holding:0-99"], "map": [
            { "tag": "h", "area": "hr", "addr": 1 }, { "tag": "i", "area": "Input", "addr": 2 }, { "tag": "d", "area": "di", "addr": 3 },
            { "tag": "r", "addr": 4, "access": "RO" } ] },
        { "type": "opcua_client", "endpoint": "opc.tcp://h:4840", "map": [ { "tag": "o", "node": "ns=2;s=x", "access": "wo" } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "obj", "w": 10, "h": 10 }, { "type": "container", "children": [] } ] })json");
    const Said s = check_both(p);
    for(const auto& x : s.problems) MESSAGE("problem: " << x);
    for(const auto& x : s.advice) MESSAGE("advice: " << x);
    for(const char* want : {
            "schedules[0] (every): days \"all\": write \"daily\" (another name of it)", "schedules[1] (fri): days \"Mon\": write \"mon\" (the same for the device)",
            "simulation: items[0]: mode \"sawtooth\": write \"ramp\" (another name of it)", "simulation: items[1]: mode \"Sine\": write \"sine\" (the same for the device)",
            "drivers[0] (modbus_tcp): map[0]: area \"hr\": write \"holding\" (another name of it)", "map[1]: area \"Input\": write \"input\" (the same for the device)",
            "map[2]: area \"di\": write \"discrete\" (another name of it)", "map[3]: access \"RO\": write it in small letters (\"ro\")",
            "children[0] (panel): type \"obj\": write \"panel\" (another name of it)", "children[1] (panel): type \"container\": write \"panel\" (another name of it)" }) {
        CAPTURE(want);
        CHECK(has(s.advice, want));
    }
    // ("hr" was "not holding ..." and "obj" an unknown type: the runtime reads both - D7, D8)
    CHECK(s.problems.empty());
    // an unknown value is still a problem
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "h", "type": "int" } ],
      "simulation": { "items": [ { "tag": "h", "mode": "zigzag" } ] },
      "drivers": [ { "type": "modbus_tcp", "host": "h", "write_ranges": ["holding:0-99"], "map": [ { "tag": "h", "area": "hreg", "addr": 1, "access": "r0" } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "objekt" } ] })json");
    const Said t = check_both(p);
    for(const char* want : { "simulation: items[0]: mode \"zigzag\" is not one of sine, triangle, ramp, square, random, counter, cycle, follow",
                             "map[0]: area \"hreg\" is not one of holding, input, coil, discrete (it is taken as holding)",
                             "map[0]: access \"r0\" is not ro, rw or wo (it is taken as ro: the value is not written)", "unknown widget type \"objekt\"" }) {
        CAPTURE(want);
        CHECK(has(t.problems, want));
    }
}

TEST_CASE("check: a driver of another type name and a sim driver are advice: the official type, \"simulation\" (#452)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "t", "type": "float" } ],
      "simulation": { "items": [ { "tag": "t" } ] },
      "drivers": [ { "type": "sim", "items": [ { "tag": "t", "mode": "sawtooth" } ] }, { "type": "sim", "name": "demo", "enabled": false, "items": [] },
                   { "type": "opcua", "security": "none" }, { "type": "ethernet_ip", "name": "line", "host": "h", "path": "1,0" } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const Said s = check_both(p);
    for(const char* want : { "drivers[0] (sim): a driver of type \"sim\": write its items under \"simulation\" (the same items)",
                             "drivers[1] (demo): a driver of type \"sim\": write its items under \"simulation\" (the same items)",
                             "drivers[0] (sim): items[0]: mode \"sawtooth\": write \"ramp\" (another name of it)",
                             "drivers[2] (opcua): type \"opcua\": write \"opcua_server\" (another name of it), with \"name\": \"opcua\" (the name it has now)",
                             "drivers[3] (line): type \"ethernet_ip\": write \"enip\" (another name of it)" }) {
        CAPTURE(want);
        CHECK(has(s.advice, want));
    }
    CHECK_FALSE(has(s.advice, "\"enip\" (another name of it), with"));        // (it has a name: it keeps it)
    // (both run, as they always did: the section is one more sim driver - nothing about that is a problem)
    CHECK_FALSE(has(s.problems, "sim"));
}

// The designer's Save writes a value written with another name in its official spelling (#452): tests/assets/aliases/
// before is a project full of them, saved/ what the designer's Save writes of it (tools/designer/test/model.test.js
// makes it and compares). The runtime reads both alike: the same problems; the advice of another name is gone.
TEST_CASE("check: a project the designer saved has no advice of another name left, and the same problems as before (#452)")
{
    const fs::path dir = hmltest::source_dir() / "tests" / "assets" / "aliases";
    auto said = [&](const char* which) {
        Said s;
        std::vector<CheckProblem> advice;
        for(const CheckProblem& x : check_project((dir / which / "project.json").generic_string(), nullptr, nullptr, &advice)) s.problems.push_back(x.line());
        for(const CheckProblem& x : advice) s.advice.push_back(x.line());
        for(const auto& l : s.advice) MESSAGE(which << " advice: " << l);
        return s;
    };
    const Said before = said("before"), saved = said("saved");
    auto other_names = [](const Said& s) {
        size_t n = 0;
        for(const auto& l : s.advice) if(l.find("(another name of it)") != std::string::npos || l.find("(the same for the device)") != std::string::npos) n++;
        return n;
    };
    CHECK(other_names(before) == 18);                                   // (every value the Save writes otherwise)
    CHECK(other_names(saved) == 0);
    CHECK(saved.problems == before.problems);
    CHECK(has(saved.advice, "a driver of type \"sim\": write its items under \"simulation\""));     // (a Save moves no driver: that is asked)
}

TEST_CASE("check: the numbers of the drivers in the table (schema.js) are the ones the drivers take (driver_number_range; #452 D5)")
{
    // every setting of every driver type, and the "unit_id" of a Modbus row: a range in the table if and only if the
    // drivers have one, and the same one (the designer's problems list and its fields read the table)
    const json& values = schema()["values"];
    size_t compared = 0;
    for(auto t = schema()["drivers"].begin(); t != schema()["drivers"].end(); ++t) {
        const std::string type = t.key();
        std::vector<std::pair<std::string, std::string>> keys;              // place, key
        for(const json& k : t.value()["keys"]) keys.push_back({ "drv:" + type, k.get<std::string>() });
        if(t.value()["tables"].contains("map")) keys.push_back({ "drv:" + type + ".map", "unit_id" });
        for(const auto& [place, key] : keys) {
            CAPTURE(place);
            CAPTURE(key);
            const json* s = values.contains(place) && values[place].contains(key) ? &values[place][key] : nullptr;
            const bool ranged = s && s->contains("min") && s->contains("max");
            const DriverNumberRange* r = driver_number_range(type, key);
            if(place.find(".map") != std::string::npos && !r) continue;     // (only Modbus has a unit per row)
            CHECK(ranged == (r != nullptr));
            if(!ranged || !r) continue;
            compared++;
            CHECK((*s)["min"].get<double>() == r->min);
            CHECK((*s)["max"].get<double>() == r->max);
            CHECK(s->value("whole", false) == r->whole);
            CHECK(s->value("address", false) == r->address);
            // an address outside is a problem (the driver is not started), a time or a count advice (the nearest is used)
            CHECK(s->value("out", std::string()) == (r->address ? "problem" : "advice"));
        }
    }
    CHECK(compared > 60);
}

TEST_CASE("check: a text where the table wants a number - a problem where --check refused one before, read as the runtime reads it elsewhere (#452 U1)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "n", "type": "int" } ],
      "data_log": { "groups": [ { "name": "g", "tags": ["n"] } ] }, "screen_saver": { "after_s": "60" },
      "mail": { "host": "smtp.example.com", "from": "a@example.com", "to": "b@example.com", "queue": "1000", "retries": null } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "bar_chart", "group": "g", "tag": "n", "bars": "100" },
      { "type": "bar_chart", "group": "g", "tag": "n", "bars": "12" } ] })json");
    const Said s = check_both(p);
    for(const auto& x : s.problems) MESSAGE("problem: " << x);
    for(const auto& x : s.advice) MESSAGE("advice: " << x);
    CHECK(has(s.problems, "children[0] (bar_chart): bars \"100\": 1 .. 48"));            // (jnum reads "100": as --check did)
    CHECK_FALSE(has(s.problems, "children[1] (bar_chart)"));
    CHECK(has(s.problems, "screen_saver: after_s \"60\" is not a number (0 or more)"));     // (--check refused a text here before)
    CHECK(has(s.advice, "mail: queue \"1000\": 1 .. 500 (a whole number) - the device uses 500"));
    CHECK(has(s.advice, "mail: retries null is not a number - the device uses 5"));
    // (a word where the table has values, and no text at all: the runtime takes the default - advice)
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "locale": { "date": 5 }, "scanner": { "end": true } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const Said t = check_both(p);
    CHECK(t.problems.empty());
    CHECK(has(t.advice, "locale: date 5 is not one of ymd, dmy, mdy - the device uses \"ymd\""));
    CHECK(has(t.advice, "scanner: end true is not one of enter, timeout - the device uses \"enter\""));
}

// #483: a driver's name is its ID - its "name", else its type. Two of one name (after that) are a problem: nothing is
// numbered any more. A switched-off one counts (System > Driver switches it on).
TEST_CASE("check: a driver's name is its ID - two of one name (two of a type without \"name\", a name written twice, one switched off) are a problem; one driver of a type needs no name (#483)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "x", "type": "int" }, { "name": "y", "type": "int" }, { "name": "z", "type": "int" }, { "name": "w", "type": "int" }, { "name": "v", "type": "int" } ],
      "drivers": [
        { "type": "modbus_tcp", "host": "h", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "x", "addr": 1 } ] },
        { "type": "modbus_tcp", "host": "h", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "y", "addr": 2 } ] },
        { "type": "slmp", "name": "plc", "host": "h", "write_ranges": [ "D0-D9" ], "map": [ { "tag": "z", "addr": "D1" } ] },
        { "type": "slmp", "name": "plc", "enabled": false, "host": "h2", "write_ranges": [ "D0-D9" ], "map": [ { "tag": "w", "addr": "D1" } ] },
        { "type": "fins", "host": "h", "write_ranges": [ "DM0-DM9" ], "map": [ { "tag": "v", "addr": "DM1" } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    const Said s = check_both(p);
    for(const auto& x : s.problems) MESSAGE("problem: " << x);
    CHECK(has(s.problems, "drivers[1] (modbus_tcp): no \"name\", and its type is also the name of drivers[0] - a driver's name is its ID (its tags, its "
                          "\"No connection\" alarm, sys.comm.lost.modbus_tcp, its settings on the device): give each driver its own \"name\""));
    CHECK(has(s.problems, "drivers[3] (plc): \"name\": \"plc\" is also the name of drivers[2] - a driver's name is its ID"));
    CHECK_FALSE(has(s.problems, "drivers[0] (modbus_tcp): no \"name\""));
    CHECK_FALSE(has(s.problems, "drivers[4]"));                    // (one fins without a name: its type is its name - an old project keeps working)
    CHECK_FALSE(has(s.advice, "is also the name of"));
}

// An old project that relied on "<name>#2" (0.11.0 numbered the second driver of one name): sys.comm.lost.<name>#2 finds no
// tag now - advice: name the drivers
TEST_CASE("check: sys.comm.lost.<name>#2 of 0.11.0 is advice - name the drivers (#483)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "x", "type": "int" }, { "name": "y", "type": "int" } ],
      "alarms": { "items": [ { "name": "lost2", "tag": "sys.comm.lost.modbus_tcp#2", "condition": "true", "message": "second PLC lost" } ] },
      "drivers": [
        { "type": "modbus_tcp", "host": "h", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "x", "addr": 1 } ] },
        { "type": "modbus_tcp", "name": "press", "host": "h", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "y", "addr": 2 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "led", "bind": { "visible": "sys.comm.lost.modbus_tcp#3" } },
                                                              { "type": "led", "bind": { "visible": "sys.comm.lost.modbus_tcp" } } ] })json");
    const Said s = check_both(p);
    for(const auto& x : s.advice) MESSAGE("advice: " << x);
    CHECK(has(s.advice, "alarms.items[0] (lost2): tag: \"sys.comm.lost.modbus_tcp#2\": up to 0.11.0 the second driver of one name was called \"<name>#2\" - drivers are not numbered "
                        "any more: give each driver its own \"name\" and name its tag sys.comm.lost.<that name>"));
    CHECK(has(s.advice, "children[0] (led): bind.visible: \"sys.comm.lost.modbus_tcp#3\": up to 0.11.0"));
    CHECK_FALSE(has(s.advice, "\"sys.comm.lost.modbus_tcp\":"));
}

// The designer's Save names an old project's drivers as 0.11.0 ran them ("modbus_tcp#2"): a name with "#" is a name like
// any other - its tag sys.comm.lost.modbus_tcp#2, its alarm, its System > Driver page; no advice, no problem (Q5B-2)
TEST_CASE("check: a driver named \"modbus_tcp#2\" (the designer's Save of a 0.11.0 project) - its sys.comm.lost tag is no advice, the name no problem")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "x", "type": "int" }, { "name": "y", "type": "int" } ],
      "alarms": { "items": [ { "name": "lost2", "tag": "sys.comm.lost.modbus_tcp#2", "condition": "true", "message": "second PLC lost" } ] },
      "drivers": [
        { "type": "modbus_tcp", "name": "modbus_tcp", "host": "h", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "x", "addr": 1 } ] },
        { "type": "modbus_tcp", "name": "modbus_tcp#2", "host": "h", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "y", "addr": 2 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "led", "bind": { "visible": "sys.comm.lost.modbus_tcp#2" } },
                                                              { "type": "button", "text": "PLC 2", "on_click": { "action": "goto", "screen": "__system_driver_modbus_tcp_2" } } ] })json");
    const Said s = check_both(p);
    for(const auto& x : s.problems) MESSAGE("problem: " << x);
    for(const auto& x : s.advice) MESSAGE("advice: " << x);
    CHECK_FALSE(has(s.advice, "up to 0.11.0"));
    CHECK_FALSE(has(s.problems, "modbus_tcp#2"));
    CHECK_FALSE(has(s.problems, "unknown screen"));
    CHECK_FALSE(has(s.problems, "is also the name of"));
}

TEST_CASE("check: a Modbus RTU / ASCII line too slow for its rows - a round would take longer than the values may be old: advice (#483)")
{
    Proj p;
    // 120 rows at 9600 baud 8N1: 22 characters a request (8 + 5 + 2 data + 7 of silence) x 10 bits = 23 ms -> 2.75 s a round
    auto drv = [](const char* type, int rows, int poll, int baud) {
        json m = json::array();
        for(int i = 0; i < rows; i++) m.push_back({ { "tag", "t" + std::to_string(i) }, { "area", "holding" }, { "addr", i } });
        m.push_back({ { "tag", "t0" }, { "area", "holding" }, { "addr", 900 }, { "access", "wo" } });     // (written only: not read)
        return json{ { "type", type }, { "device", "COM9" }, { "baud", baud }, { "poll_ms", poll }, { "write_ranges", json::array({ "holding:0-999" }) }, { "map", m } };
    };
    json tags = json::array();
    for(int i = 0; i < 120; i++) tags.push_back({ { "name", "t" + std::to_string(i) }, { "type", "int" } });
    json pj = { { "start_screen", "a" }, { "screens", json::array({ "screens/a.json" }) }, { "tags", tags },
                { "drivers", json::array({ drv("modbus_rtu", 120, 200, 9600), drv("modbus_rtu", 60, 200, 9600), drv("modbus_rtu", 120, 1000, 9600),
                                           drv("modbus_rtu", 120, 200, 115200), drv("modbus_ascii", 70, 200, 9600) }) } };
    for(size_t i = 0; i < pj["drivers"].size(); i++) pj["drivers"][i]["name"] = "line" + std::to_string(i);
    p.write("project.json", pj.dump());
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    std::vector<CheckProblem> advice;
    check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    std::vector<std::string> a;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    CHECK(has(a, "drivers[0] (line0): a round of reading takes at least 2.8 s (120 rows, one request each, at 9600 baud"));
    CHECK(has(a, "longer than the 2.0 s after which the values are shown as old: raise poll_ms (the limit is 5 x poll_ms) or read fewer rows"));
    CHECK_FALSE(has(a, "drivers[1] (line1): a round of reading"));          // 1.4 s
    CHECK_FALSE(has(a, "drivers[2] (line2): a round of reading"));          // the limit is 5 s
    CHECK_FALSE(has(a, "drivers[3] (line3): a round of reading"));          // 115200 baud
    CHECK(has(a, "drivers[4] (line4): a round of reading takes at least"));  // ASCII, 7E1: 70 rows x 32 characters x 10 bits = 2.3 s
}

// #487: "overflow" of a panel - with "scrollable": true a problem, a child beyond it advice, a value outside 1 .. 1024 advice
TEST_CASE("check: panel overflow - with scrollable true a problem; a child or its x / y animation beyond N is advice")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "panel", "w": 100, "h": 60, "overflow": 20, "style": { "pad": 0 }, "children": [
        { "type": "button", "x": 90, "y": 10, "w": 30, "h": 30 },
        { "type": "button", "x": 90, "y": 10, "w": 40, "h": 30 },
        { "type": "label", "x": -25, "y": 0 },
        { "type": "led", "x": 0, "y": 0, "w": 10, "h": 10, "animate": { "prop": "y", "from": 0, "to": 75 } },
        { "type": "led", "x": 0, "y": 0, "w": 10, "h": 10, "animate": [ { "prop": "opa", "to": 0 }, { "prop": "x", "from": -10, "to": 120 } ] },
        { "type": "button", "align": "center", "x": 300, "w": 30, "h": 30 },
        { "type": "button", "x": 0, "y": 0, "w": "200%", "h": 30 } ] },
      { "type": "panel", "w": 100, "h": 60, "overflow": 20, "scrollable": true, "children": [] },
      { "type": "panel", "w": 100, "h": 60, "overflow": 2000, "scrollable": false, "children": [] },
      { "type": "panel", "w": 100, "h": 60, "children": [ { "type": "button", "x": 300, "w": 30, "h": 30 } ] },
      { "type": "panel", "w": 100, "h": 60, "overflow": 10, "style": { "pad": 0, "pad_left": 30, "border_width": 2 }, "children": [
        { "type": "button", "x": -40, "w": 20, "h": 20 }, { "type": "button", "x": -50, "w": 20, "h": 20 } ] },
      { "type": "panel", "w": 100, "h": 60, "overflow": 10, "flex": "row", "children": [ { "type": "button", "x": 300, "w": 30, "h": 30 } ] },
      { "type": "panel", "x": 0, "y": 0, "w": 100, "h": 60, "overflow": 10, "children": [ { "type": "button", "x": 90, "y": 0, "w": 30, "h": 30 } ] } ] })json");
    const Said s = check_both(p);
    CHECK_FALSE(has(s.advice, "children[0].children[0] (button): reaches"));                 // 20 px outside: shown
    CHECK(has(s.advice, "children[0].children[1] (button): reaches 30 px outside its panel, which shows 20 (\"overflow\"): the part beyond is cut and cannot be pressed"));
    CHECK(has(s.advice, "children[0].children[2] (label): reaches 25 px outside"));
    CHECK(has(s.advice, "children[0].children[3] (led): reaches 25 px outside"));     // y up to 75: 75 + 10 - 60
    CHECK(has(s.advice, "children[0].children[4] (led): reaches 30 px outside"));     // x up to 120: 120 + 10 - 100
    CHECK_FALSE(has(s.advice, "children[0].children[5] (button): reaches"));                 // aligned: not measured
    CHECK_FALSE(has(s.advice, "children[0].children[6] (button): reaches"));                 // a size in %: not measured
    CHECK(has(s.problems, "children[1] (panel): overflow and \"scrollable\": true: a panel that shows its children outside it does not scroll"));
    CHECK_FALSE(has(s.problems, "children[2] (panel)"));
    CHECK(has(s.advice, "children[2] (panel): overflow 2000: 1 .. 1024 (a whole number) - the device uses 1024"));
    CHECK_FALSE(has(s.advice, "children[3].children[0] (button): reaches"));                  // no overflow: not said
    CHECK_FALSE(has(s.advice, "children[4].children[0] (button): reaches"));                  // 2 + 30 - 40 = -8: within 10
    CHECK(has(s.advice, "children[4].children[1] (button): reaches 18 px outside"));
    CHECK_FALSE(has(s.advice, "children[5].children[0] (button): reaches"));                  // flex: not measured
    CHECK(has(s.advice, "children[6].children[0] (button): reaches 34 px outside"));  // the pad not stated: 14 - 14 + 90 + 30 - 100
}

TEST_CASE("check: inc / dec / toggle of a tag its device does not read back (\"wo\") or that an MQTT broker gives - refused at run time, a problem here (#531)" * doctest::test_suite("safety"))
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a",
      "tags": [ { "name": "rw", "type": "int" }, { "name": "wo", "type": "int" }, { "name": "sub", "type": "int" }, { "name": "hmi", "type": "int" } ],
      "drivers": [ { "type": "modbus_tcp", "host": "h", "map": [ { "tag": "rw", "addr": 0 }, { "tag": "wo", "addr": 1, "access": "wo" } ] },
                   { "type": "mqtt", "host": "b", "tls": false, "subscribe": [ { "tag": "sub", "topic": "s" } ] } ],
      "screens": [ { "name": "a", "children": [
        { "type": "button", "on_click": [ { "action": "inc", "tag": "rw" }, { "action": "dec", "tag": "hmi" }, { "action": "set", "tag": "wo", "value": 1 } ] },
        { "type": "button", "on_click": { "action": "inc", "tag": "wo" } },
        { "type": "button", "on_click": { "action": "toggle", "tag": "sub" } } ] } ] })json");
    const auto lines = p.check();
    for(const auto& l : lines) MESSAGE(l);
    CHECK(has(lines, "children[1] (button): on_click (inc): \"wo\": its row of \"modbus_tcp\" is write only (\"wo\"): the device does not read it back - inc counts"));
    CHECK(has(lines, "children[2] (button): on_click (toggle): \"sub\": its value comes from an MQTT broker (subscribe)"));
    CHECK_FALSE(has(lines, "children[0]"));             // (a tag it reads and writes, a tag of the HMI, a "set" of the "wo" one)
}

TEST_CASE("check: the colours of a widget and of its styles - one the runtime cannot read is said")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [], "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "label", "text": "ok", "style": { "bg_color": "#fff", "text_color": "red", "border_color": "#123456" } },
      { "type": "label", "text": "x", "style": { "bg_color": "lightblue" }, "style_pressed": { "text_color": "#12" } },
      { "type": "meter", "needle_color": 7, "style": { "bg_color": "none" } },
      { "type": "shape", "fill": "#zzz", "style": { "border_color": "none" } } ] })json");
    const auto lines = p.check();
    for(const auto& l : lines) MESSAGE(l);
    const std::string hint = " is not a colour (\"#rrggbb\", \"#rgb\" or a palette name)";
    CHECK(has(lines, "children[1] (label): style.bg_color: \"lightblue\"" + hint));
    CHECK(has(lines, "children[1] (label): style_pressed.text_color: \"#12\"" + hint));
    CHECK(has(lines, "children[2] (meter): needle_color: 7" + hint));
    CHECK(has(lines, "children[2] (meter): style.bg_color: \"none\"" + hint));        // ("none": a shape's fill / stroke only)
    CHECK(has(lines, "children[3] (shape): style.border_color: \"none\"" + hint));
    CHECK(has(lines, "children[3] (shape): fill: \"#zzz\""));
    CHECK_FALSE(has(lines, "children[3] (shape): fill: \"#zzz\" is not a colour (\"#rrggbb\", \"#rgb\" or"));  // (said once, by the shape check)
    CHECK_FALSE(has(lines, "children[0]"));
}

TEST_CASE("check: shapes and lines")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "lvl", "type": "float" } ], "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "shape", "name": "ok_shape", "shape": "ellipse", "w": 80, "h": 60, "fill": "#2196f3", "empty_fill": "none", "stroke": "red",
        "stroke_width": 2, "stroke_dasharray": [4, 2], "bind": { "value": "lvl", "fill": "lvl" } },
      { "type": "shape", "name": "ok_poly", "shape": "polygon", "w": 80, "h": 60, "points": [[0,0],[80,0],[40,60]] },
      { "type": "line", "name": "ok_line", "points": [[0,0],[120,60]], "stroke": "#000", "stroke_width": 3, "stroke_dasharray": [6, 3],
        "stroke_linecap": "round", "stroke_linejoin": "bevel", "marker_end": "arrow" },
      { "type": "shape", "name": "few", "shape": "polygon", "points": [[0,0],[10,10]] },
      { "type": "shape", "name": "none_pts", "shape": "polygon" },
      { "type": "shape", "name": "outside", "shape": "polygon", "w": 50, "h": 50, "points": [[0,0],[80,0],[40,60]] },
      { "type": "shape", "name": "badpt", "shape": "polygon", "points": [[0,0],[10,10],[5]] },
      { "type": "shape", "name": "dash_neg", "stroke_dasharray": [4, -1] },
      { "type": "line", "name": "dash_zero", "points": [[0,0],[9,9]], "stroke_dasharray": [0, 0] },
      { "type": "shape", "name": "dash_text", "stroke_dasharray": "4 2" },
      { "type": "shape", "name": "range", "min": 10, "max": 10 },
      { "type": "shape", "name": "badcol", "fill": "#12", "stroke": "bluish", "empty_fill": 5 },
      { "type": "shape", "name": "styled", "style": { "bg_color": "#fff", "radius": 4, "opa": 128 }, "style_pressed": { "shadow_width": 6 } },
      { "type": "shape", "name": "kind", "shape": "star", "stroke_width": -1, "stroke_linejoin": "x" },
      { "type": "line", "name": "marker", "points": [[0,0],[9,9]], "marker_start": "dot", "stroke_linecap": "x" },
      { "type": "shape", "name": "mapfill", "bind": { "fill": { "tag": "lvl", "map": { "0": "red", "1": "green" } } } },
      { "type": "shape", "name": "textpts", "points": "0,0 9,9" } ] })json");
    std::vector<CheckProblem> advice;
    std::vector<std::string> lines, adv;
    for(const CheckProblem& x : check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice)) lines.push_back(x.line());
    for(const CheckProblem& x : advice) adv.push_back(x.line());
    for(const auto& l : lines) MESSAGE(l);
    for(const auto& l : adv) MESSAGE("advice: ", l);
    // every message whole, with the place of its own widget
    auto at = [](int i, const char* type) { return std::string("screens/a.json: children[") + std::to_string(i) + "] (" + type + "): "; };
    auto exact = [](const std::vector<std::string>& v, const std::string& line) { return std::find(v.begin(), v.end(), line) != v.end(); };
    const std::string need3 = "polygon needs \"points\" with at least 3 [x, y]";
    CHECK(exact(lines, at(3, "shape") + need3));
    CHECK(exact(lines, at(4, "shape") + need3));
    CHECK_FALSE(has(lines, "children[6] (shape): polygon needs"));   // (3 points, one bad: that one is named)
    CHECK(exact(lines, at(6, "shape") + "points[2] is not [x, y]"));
    CHECK(exact(adv, at(5, "shape") + "points outside w / h are drawn, but taps and the designer's box cover w / h only"));
    CHECK_FALSE(has(lines, "children[5] (shape): polygon needs"));
    CHECK(exact(lines, at(7, "shape") + "stroke_dasharray is a list of numbers, 0 or more: [dash, gap, ...]"));
    CHECK(exact(lines, at(8, "line") + "stroke_dasharray: all zeros draws no line (the runtime ignores it)"));
    CHECK(exact(lines, at(9, "shape") + "stroke_dasharray is a list of numbers, 0 or more: [dash, gap, ...]"));
    CHECK(exact(lines, at(10, "shape") + "max has to be above min"));
    const std::string hint = " is not a colour (\"#rrggbb\", \"#rgb\", a palette name or \"none\")";
    CHECK(exact(lines, at(11, "shape") + "fill: \"#12\"" + hint));
    CHECK(exact(lines, at(11, "shape") + "stroke: \"bluish\"" + hint));
    CHECK(exact(lines, at(11, "shape") + "empty_fill: 5" + hint));
    const std::string box = " styles a box behind the shape, not the shape";
    CHECK(exact(adv, at(12, "shape") + "a shape is drawn by fill / stroke / rx: style.bg_color" + box));
    CHECK(exact(adv, at(12, "shape") + "a shape is drawn by fill / stroke / rx: style.radius" + box));
    CHECK(exact(adv, at(12, "shape") + "a shape is drawn by fill / stroke / rx: style_pressed.shadow_width" + box));
    CHECK_FALSE(has(adv, "style.opa"));                           // (opa fades the shape too)
    CHECK(exact(lines, at(13, "shape") + "shape \"star\" is not one of rect, ellipse, polygon, pie"));
    CHECK(exact(lines, at(13, "shape") + "stroke_linejoin \"x\" is not one of miter, round, bevel"));
    CHECK(exact(lines, at(13, "shape") + "stroke_width -1: 0 or more"));
    CHECK(exact(lines, at(14, "line") + "marker_start \"dot\" is not one of none, arrow"));
    CHECK(exact(lines, at(14, "line") + "stroke_linecap \"x\" is not one of butt, round, square"));
    // a colour map by value with no "default": as for bg_color
    CHECK(exact(lines, at(15, "shape") + "bind.fill: the map has no \"default\": for a value of \"lvl\" that is not in it the widget shows its own colour - give \"default\" the colour of \"unknown\""));
    // points of a shape that is not a polygon, and not a list
    CHECK(exact(lines, at(16, "shape") + "points is a list of [x, y]"));
    // the correct widgets are not named
    CHECK_FALSE(has(lines, "children[0]"));
    CHECK_FALSE(has(lines, "children[1]"));
    CHECK_FALSE(has(lines, "children[2]"));
    CHECK_FALSE(has(adv, "children[0]"));
    CHECK_FALSE(has(adv, "children[1]"));
    CHECK_FALSE(has(adv, "children[2]"));
}

TEST_CASE("check: bind.fill / bind.stroke on a widget that has no fill / stroke")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "tags": [ { "name": "st", "type": "bool" } ], "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "shape", "name": "ok_shape", "bind": { "fill": "st", "stroke": "st" } },
      { "type": "line", "name": "ok_line", "points": [[0,0],[9,9]], "bind": { "stroke": "st" } },
      { "type": "button", "name": "btn", "bind": { "fill": { "tag": "st", "map": { "true": "#f00" } } } },
      { "type": "panel", "name": "pnl", "bind": { "stroke": "st" } },
      { "type": "line", "name": "line_fill", "points": [[0,0],[9,9]], "bind": { "fill": "st" } } ] })json");
    std::vector<std::string> lines;
    for(const CheckProblem& x : check_project((p.dir / "project.json").generic_string())) lines.push_back(x.line());
    for(const auto& l : lines) MESSAGE(l);
    auto exact = [&](const std::string& line) { return std::find(lines.begin(), lines.end(), line) != lines.end(); };
    CHECK(exact("screens/a.json: children[2] (button): bind.fill does nothing on a button: it colours the inside of a \"shape\" (a widget's background: bind.bg_color)"));
    CHECK(exact("screens/a.json: children[3] (panel): bind.stroke does nothing on a panel: it colours the outline of a \"shape\" or a \"line\" (a widget's border: bind.border_color)"));
    CHECK(exact("screens/a.json: children[4] (line): bind.fill does nothing on a line: it colours the inside of a \"shape\" (a line's colour: bind.stroke)"));
    CHECK_FALSE(has(lines, "children[0]"));
    CHECK_FALSE(has(lines, "children[1]"));
}

TEST_CASE("check: the old line style keys name the new ones")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
      { "type": "line", "name": "old", "points": [[0,0],[9,9]], "style": { "line_color": "red", "line_width": 3, "line_rounded": true } },
      { "type": "line", "name": "new", "points": [[0,0],[9,9]], "stroke": "red", "stroke_width": 3, "stroke_linecap": "round" } ] })json");
    std::vector<std::string> lines;
    for(const CheckProblem& x : check_project((p.dir / "project.json").generic_string())) lines.push_back(x.line());
    for(const auto& l : lines) MESSAGE(l);
    auto exact = [&](const std::string& line) { return std::find(lines.begin(), lines.end(), line) != lines.end(); };
    const std::string at = "screens/a.json: children[0] (line): ";
    CHECK(exact(at + "style.line_color no longer draws a line: use stroke / stroke_width / stroke_linecap: \"round\""));
    CHECK(exact(at + "style.line_width no longer draws a line: use stroke / stroke_width / stroke_linecap: \"round\""));
    CHECK(exact(at + "style.line_rounded no longer draws a line: use stroke / stroke_width / stroke_linecap: \"round\""));
    CHECK_FALSE(has(lines, "children[1]"));
}

TEST_CASE("check: \"from\" of a tag - a name that is no tag, the tag itself, a ring; a script's result without it is advised (#718)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "flow" }, { "name": "mode", "type": "bool" }, { "name": "total" }, { "name": "rate" }, { "name": "ok", "from": [ "flow" ] },
                { "name": "bad", "from": [ "ghost", "bad" ] }, { "name": "r1", "from": [ "r2" ] }, { "name": "r2", "from": [ "r1" ] }, { "name": "one", "from": "flow" }, { "name": "level" } ],
      "scripts": [ { "name": "sum", "trigger": "interval", "code": "tag.total = tag.flow * 60\ntag.ok = tag.flow\nif tag[\"mode\"] then tag.rate = 1 end" },
                   { "name": "own", "code": "tag.rate = tag.rate + 1" },
                   { "name": "sp", "code": "tag.mode = tag.level > 3" }, { "name": "inc", "code": "tag.flow = tag.flow + 1" } ],
      "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.2", "map": [ { "tag": "flow", "area": "holding", "addr": 1 }, { "tag": "mode", "area": "coil", "addr": 1 },
                                                                         { "tag": "level", "area": "input", "addr": 1 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    std::vector<CheckProblem> advice;
    std::vector<std::string> lines, a;
    for(const CheckProblem& x : check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice)) lines.push_back(x.line());
    for(const CheckProblem& x : advice) a.push_back(x.line());
    CHECK(has(lines, "tags[5] (bad): \"from\": no tag \"ghost\""));
    CHECK(has(lines, "tags[5] (bad): \"from\" names the tag itself"));
    CHECK(has(lines, "\"from\" goes round: r1 <- r2 <- r1"));
    CHECK(has(lines, "tags[8] (one): \"from\" is a list of tags"));
    CHECK_FALSE(has(lines, "tags[4] (ok)"));
    // advice: total and rate are written by a script that reads the PLC's flow / mode; ok has "from"
    CHECK(has(a, "tags[2] (total): the script \"sum\" writes it and reads flow, mode of a device: if its value is made from them, add \"from\": [\"flow\", \"mode\"]"));
    CHECK(has(a, "tags[3] (rate):"));
    CHECK_FALSE(has(a, "tags[4] (ok)"));
    // a tag of the PLC a script writes from another one of a device (#749): "from" holds the write; not from itself
    CHECK(has(a, "tags[1] (mode): the script \"sp\" writes it to its device and reads level of a device: if its value is made from them, add \"from\": [\"level\"] - then it is not written"));
    CHECK_FALSE(has(a, "tags[0] (flow)"));
}

TEST_CASE("check: an alarm value written as a text for a bool / number tag - \"x80\" is read as 0 (\"true\" is 1); enabled / ack not true or false (#720)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "run", "type": "bool" }, { "name": "temp" }, { "name": "name", "type": "string" } ],
      "alarms": { "items": [
        { "name": "t1", "tag": "run", "condition": "eq", "value": "true" },
        { "name": "t2", "tag": "temp", "condition": "gt", "value": "x80" },
        { "name": "t3", "tag": "temp", "condition": "gt", "value": "８０" },
        { "name": "t4", "tag": "temp", "condition": "gt", "value": "80x" },
        { "name": "ok1", "tag": "temp", "condition": "gt", "value": "80" },
        { "name": "ok2", "tag": "run", "condition": "eq", "value": true },
        { "name": "ok3", "tag": "name", "condition": "eq", "value": "true" },
        { "name": "s1", "tag": "temp", "condition": "gt", "value": 80, "suppress_tag": "run", "suppress_condition": "eq", "suppress_value": "on" },
        { "name": "e1", "tag": "run", "enabled": "yes", "ack": 1 },
        { "name": "e2", "tag": "run", "enabled": false } ] } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [ { "type": "label", "bind": "run" }, { "type": "label", "bind": "temp" }, { "type": "label", "bind": "name" } ] })json");
    std::vector<CheckProblem> advice;
    std::vector<std::string> lines, a;
    for(const CheckProblem& x : check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice)) lines.push_back(x.line());
    for(const CheckProblem& x : advice) a.push_back(x.line());
    CHECK_FALSE(has(lines, "(t1)"));                             // ("true": 1 - alarm.cpp text_number)
    CHECK(has(lines, "alarms.items[1] (t2): value \"x80\" is not a number: the tag \"temp\" is float, and it is read as 0"));
    CHECK(has(lines, "alarms.items[2] (t3): value \"８０\" is not a number"));
    CHECK(has(lines, "alarms.items[3] (t4): value \"80x\" is not a number: the tag \"temp\" is float, and it is read as 80"));
    CHECK_FALSE(has(lines, "(ok1)"));
    CHECK_FALSE(has(lines, "(ok2)"));
    CHECK_FALSE(has(lines, "(ok3)"));
    CHECK_FALSE(has(lines, "(s1)"));
    CHECK(has(lines, "alarms.items[8] (e1): \"enabled\": \"yes\" is not true or false: it is taken as false"));
    CHECK(has(lines, "alarms.items[8] (e1): \"ack\": 1 is not true or false: it is taken as true"));
    CHECK(has(a, "alarms.items[9] (e2): \"enabled\": false - the alarm is switched off"));
}

TEST_CASE("check: advice - the sound off from the start (#719); a pressed widget under the corner sign of the runtime (#722)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json", "screens/b.json", "screens/c.json", "screens/d.json", "screens/e.json", "screens/f.json", "screens/g.json" ], "display": { "width": 480, "height": 320 },
      "tags": [ { "name": "t" } ], "sound": { "mute": true },
      "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.2", "map": [ { "tag": "t", "area": "holding", "addr": 1 } ] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "x": 400, "y": 0, "w": 80, "h": 40, "on_click": { "action": "goto", "screen": "b" } },
        { "type": "button", "x": 300, "y": 0, "w": 80, "h": 40, "on_click": { "action": "goto", "screen": "b" } },
        { "type": "button", "align": "top_right", "x": -10, "y": 5, "w": 60, "h": 30 },
        { "type": "label", "x": 400, "y": 0, "w": 80, "h": 40, "bind": "t" },
        { "type": "button", "x": 400, "y": 50, "w": 80, "h": 40 } ] })json");
    p.write("screens/b.json", R"json({ "name": "b", "children": [ { "type": "button", "x": 0, "y": 0, "w": 60, "h": 40, "on_click": { "action": "goto", "screen": "a" } } ] })json");
    // a screen with a place for the sign ("comm_badge", in a panel), and one built on it: the corner is free there
    p.write("screens/c.json", R"json({ "name": "c", "children": [
        { "type": "panel", "x": 0, "y": 0, "w": 200, "h": 50, "children": [ { "type": "comm_badge" } ] },
        { "type": "button", "x": 400, "y": 0, "w": 80, "h": 40, "on_click": { "action": "goto", "screen": "a" } } ] })json");
    p.write("screens/d.json", R"json({ "name": "d", "template": "c", "children": [
        { "type": "button", "x": 400, "y": 0, "w": 80, "h": 40, "on_click": { "action": "goto", "screen": "a" } } ] })json");
    // ... and two templates down: c draws on e too (#969)
    p.write("screens/e.json", R"json({ "name": "e", "template": "d", "children": [
        { "type": "button", "x": 400, "y": 0, "w": 80, "h": 40, "on_click": { "action": "goto", "screen": "a" } } ] })json");
    // a place that is never seen, or too small for the symbol: the sign is in the corner on these (badge.cpp, #969)
    p.write("screens/f.json", R"json({ "name": "f", "children": [
        { "type": "panel", "x": 0, "y": 0, "w": 200, "h": 50, "hidden": true, "children": [ { "type": "comm_badge" } ] },
        { "type": "button", "x": 400, "y": 0, "w": 80, "h": 40, "on_click": { "action": "goto", "screen": "a" } } ] })json");
    p.write("screens/g.json", R"json({ "name": "g", "children": [
        { "type": "comm_badge", "x": 0, "y": 0, "w": 56, "h": 16 },
        { "type": "button", "x": 400, "y": 0, "w": 80, "h": 40, "on_click": { "action": "goto", "screen": "a" } } ] })json");
    std::vector<CheckProblem> advice;
    check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    std::vector<std::string> a;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    CHECK(has(a, "screens/f.json: children[1] (button): the corner sign"));
    CHECK(has(a, "screens/g.json: children[1] (button): the corner sign"));
    CHECK(has(a, "sound: \"mute\": true - the sound is off: an alarm is not heard"));
    CHECK(has(a, "screens/a.json: children[0] (button): the corner sign of the runtime (\"No connection\", \"Not sent\": the top right, 44 x 44 px) lies over it"));
    CHECK_FALSE(has(a, "screens/a.json: children[1] (button): the corner sign"));
    CHECK(has(a, "children[2] (button): the corner sign"));
    CHECK_FALSE(has(a, "children[3]"));
    CHECK_FALSE(has(a, "children[4] (button): the corner sign"));
    CHECK(has(a, "px away from the top right corner, or give the sign a place on the screen (a \"comm_badge\" widget)"));
    CHECK_FALSE(has(a, "screens/c.json: children[1]"));
    CHECK_FALSE(has(a, "screens/d.json: children[0]"));
    CHECK_FALSE(has(a, "screens/e.json: children[0]"));
}

TEST_CASE("check: \"local_port\" of SLMP / FINS - for UDP only; SLMP with it needs 4E (#715)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": [ { "name": "t" } ],
      "drivers": [
        { "type": "slmp", "name": "a", "host": "10.0.0.2", "transport": "udp", "local_port": 5010, "map": [] },
        { "type": "slmp", "name": "b", "host": "10.0.0.3", "transport": "udp", "frame": "4e", "local_port": 5010, "map": [] },
        { "type": "fins", "name": "c", "host": "10.0.0.4", "local_port": 9601, "map": [] },
        { "type": "fins", "name": "d", "host": "10.0.0.5", "transport": "udp", "local_port": 0, "map": [] } ] })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [] })json");
    std::vector<CheckProblem> advice;
    const std::vector<CheckProblem> problems = check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    std::vector<std::string> a, e;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    for(const CheckProblem& x : problems) e.push_back(x.line());
    CHECK(has(a, "drivers[0] (a): \"local_port\" with \"frame\": \"3e\": an answer that comes late can be taken for the next request - use \"4e\""));
    CHECK_FALSE(has(a, "drivers[1] (b)"));
    CHECK(has(a, "drivers[2] (c): \"local_port\" is for \"transport\": \"udp\" only: it is not used"));
    CHECK(has(e, "drivers[3] (d): local_port"));                         // (0: outside 1 .. 65535, an address - the driver is not started)
}

TEST_CASE("check: \"usability\" of the project and of a widget - keys, values, rule names (#368)")
{
    Proj p;
    p.write("project.json", R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "usability": { "touch_mm": 200, "gloves": "yes", "skip": ["contrast", "colours"], "touchmm": 9 } })json");
    p.write("screens/a.json", R"json({ "name": "a", "children": [
        { "type": "button", "usability": { "danger": "yes", "skip": ["small", "tiny"], "dangerous": true } },
        { "type": "button", "usability": { "danger": true, "skip": ["small"] } } ] })json");
    std::vector<CheckProblem> advice;
    const std::vector<CheckProblem> problems = check_project((p.dir / "project.json").generic_string(), nullptr, nullptr, &advice);
    std::vector<std::string> a, e;
    for(const CheckProblem& x : advice) a.push_back(x.line());
    for(const CheckProblem& x : problems) e.push_back(x.line());
    CHECK(has(a, "usability: touch_mm 200"));                                 // (out of 1 .. 50 mm: advice, the nearest is used)
    CHECK(has(e, "usability: gloves: true or false"));
    CHECK(has(e, "usability: usability: skip: \"colours\" is not a rule"));
    CHECK(has(e, "usability: unknown key \"touchmm\""));
    CHECK(has(e, "children[0] (button): usability: \"danger\" is true or false"));
    CHECK(has(e, "children[0] (button): usability: skip: \"tiny\" is not a rule"));
    CHECK(has(e, "children[0] (button): usability: unknown key \"dangerous\""));
    CHECK_FALSE(has(e, "children[1]"));
}
