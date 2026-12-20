// What the parts of `hml_runtime --check` share (check.cpp and check_*.cpp). Not for the rest of the runtime:
// check.hpp is.
//
//   check.cpp           check_project(): the parts in their order; what the project defines (tags, texts, groups ...),
//                       misspelled keys; what every part uses (a tag that exists, "@id", a format, a value, an image)
//   check_sections.cpp  the sections of project.json: scripts, alarms, recipes, screen saver, locale, system_access,
//                       remote, mail, uploads, scanner, transfers, sound, schedules
//   check_drivers.cpp   "drivers": their tags, their settings (the risky ones too), the maps (tags, addresses, types),
//                       simulated values, scripts that write what a device gives
//   check_screens.cpp   the screens: their files and names, templates, and every widget (keys, styles, binds,
//                       actions, animations) against the designer's schema
//   check_connect.cpp  advice: a button that does nothing, a tag nothing gives a value or nothing uses, a screen nothing opens
//   check_equipment.cpp advice and problems of "equipment": the tags and screens of each machine
//   check_glyphs.cpp    characters the font has no glyph for
//
// Everything is in hml::check_detail, an inline namespace: the names are used as before, and they cannot meet a
// name of another part of the runtime at link time.
#pragma once
#include "check.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "access.hpp"
#include "jsonutil.hpp"
#include "project_archive.hpp"
#include "project_files.hpp"
#include "util.hpp"

namespace hml {
inline namespace check_detail {

namespace fs = std::filesystem;

// What the designer knows (widget types, their keys, style keys, actions ...): check_schema.inc (check.cpp).
const json& schema();
std::set<std::string> str_set(const json& arr);
// The keys the runtime reads at a place of project.json - "mail", "alarms.items", "trend.tags" ... - : check_schema.inc
// "keys", the designer's schema.js "projectKeys". ONE table: no part of the check has a list of its own (review 5, FR11).
// (An unknown place has no keys: everything there would be said - a test walks the places the check names.)
const std::set<std::string>& known_keys(const std::string& place);
// ... of a driver type: its settings (table ""), or the columns of one of its tables ("map", "publish" ...). nullptr:
// the schema does not know the type or the table.
const std::set<std::string>* driver_known_keys(const std::string& type, const std::string& table = "");

// What is known about the project while it is checked, and the problems found so far.
struct Checker {
    std::vector<CheckProblem> out;
    fs::path dir;
    std::set<std::string> tags, screens, popups, scripts, texts, languages, books;
    std::set<std::string> driver_pages;              // "__system_driver_<key>" of the drivers of the project
    std::map<std::string, std::string> tag_types;                 // name -> "bool" / "int" / "float" / "string"
    std::set<std::string> float_said;                             // tags whose "type": "float" is written (not by default)
    std::map<std::string, std::pair<double, double>> tag_range;   // name -> min, max (when the tag has them)
    std::map<std::string, std::set<std::string>> groups;      // data log group -> its tags (empty = all)
    bool has_texts = false, has_alarms = false, has_users = false;
    bool level_said = false;                                   // "level without users" is said once, where it is first seen
    bool held_buttons = false;                                 // a widget with "on_press" and "on_release" (held down: a jog)
    std::set<std::string> device_tags;                         // tags of a PLC: those with a device (tag_devices: a PLC row)
    std::map<std::string, std::string> no_rmw_tags;            // tag -> why inc / dec / toggle of it are refused ("wo", MQTT subscribe: #531)
    std::set<std::string> log_sections;                       // "system" / "operation": the project records that log
    std::string file;                                          // the file being read

    void add(const std::string& where, const std::string& text) { out.push_back({ file, where, text }); }
    // Every key of the object `o` that is not one of `known` (a place of known_keys, or a set): "<what>: unknown key
    // "x" (ignored by the runtime)". A key that starts with "_" is a note.
    void unknown_keys(const std::string& where, const json& o, const std::set<std::string>& known, const std::string& what = "");
    void unknown_keys(const std::string& where, const json& o, const char* place, const std::string& what = "") { unknown_keys(where, o, known_keys(place), what); }
    std::vector<CheckProblem> advice;                          // not problems: said, the check still passes
    void advise(const std::string& where, const std::string& text) { advice.push_back({ file, where, text }); }
    // ONE check of range, whole number and values (issue #452, U1): every key of the object `o` that the table of keys
    // says something of at `place` ("mail", "alarms.items", "widget:trend", "drv:modbus_tcp.map" ...: check_schema.inc
    // "values", from the designer's schema.js). Outside the range or the values: a problem or advice, as the table's
    // "out" says ("advice": the runtime takes the nearest - "the device uses ..."); another name or another case of a
    // value that the runtime takes too: advice naming the official one. The same words as the designer's problems list
    // (schema.js SCHEMA.valueProblems). numbers false: the keys with a range are left out (a driver's settings: their
    // numbers are driver_number_range's, check_driver_settings).
    void check_values(const std::string& where, const json& o, const std::string& place, const std::string& what = "", bool numbers = true);
    // The value of a key as the runtime takes it, in its official spelling ("hr" -> "holding", "RO" -> "ro" for a
    // Modbus row's area / access); the value itself when the table knows no other spelling of it.
    static std::string table_value(const std::string& place, const std::string& key, const std::string& v);

    // ---- check.cpp
    json read(const std::string& rel);                         // the JSON of a file, or null (and a problem)
    static bool inside(const std::string& name);               // the name of a file inside the project folder
    // The runtime's own tags ("sys.") depend on what the project sets up: they are noted here and
    // looked up once the project is loaded (run_check), where they all exist.
    std::vector<SysTagUse> sys_uses;
    bool tag_ok(const std::string& t, const std::string& where, const std::string& what, bool writes = false);
    void need_tag(const std::string& where, const std::string& what, const json& v, bool writes = false);
    void text_id(const std::string& where, const std::string& key, const json& v);
    static std::string format_problem(const std::string& f);
    void check_format(const std::string& where, const std::string& what, const json* f);
    // (written_as_it_is: an action writes the constant - one outside the limits or with a fraction for an int tag is
    // said; a recipe refuses those itself and says so in its own words)
    void check_value_for(const std::string& where, const std::string& what, const std::string& tag, const json& v, bool written_as_it_is = true);
    void need_image(const std::string& where, const std::string& what, const std::string& src);

    // ---- check_screens.cpp
    void check_style(const std::string& where, const std::string& sel, const json& st);
    void check_shape(const std::string& where, const std::string& type, const json& w);
    void check_colours(const std::string& where, const std::string& type, const json& o, const std::string& at, bool top);
    void check_bind(const std::string& where, const json& b, const json& widget);
    void check_actions(const std::string& where, const std::string& ev, const json& acts);
    void check_animate(const std::string& where, const std::string& type, const json& list);
    // "overflow" of a panel (#487): with "scrollable": true a problem; a child that reaches beyond it advice
    void check_overflow(const std::string& where, const std::string& path, const json& panel);
    void check_pivot(const std::string& where, const std::string& type, const json& w);
    bool system_screen(const std::string& s) const;
    void check_widget(const json& w, const std::string& path, bool screen);
    void walk(const json& w, const std::string& path, bool screen, int depth = 0);
};

// The row of a device driver that reads a tag (check_driver_maps): where it is, its "access".
struct FromDevice { std::string where, access; };
// A screen of the project: the file it is in (project.json for a screen written there) and what it says.
struct Screen { std::string file; json def; };

// ---- the parts of check_project(), in the order they are called

// check.cpp
void check_definitions(Checker& c, const json& root);
void check_files_and_display(Checker& c, const json& root);
// check_sections.cpp
void check_text_ids(Checker& c, const json& root);
void check_recipe_books(Checker& c, const json& root);
// check_drivers.cpp
void check_driver_tags(Checker& c, const json& root);
void check_opcua_server(Checker& c, const json& root);
void check_mqtt_messages(Checker& c, const json& root);
void check_driver_settings(Checker& c, const json& root);
void check_driver_maps(Checker& c, const json& root, std::map<std::string, FromDevice>& from_device);
void check_tag_devices(Checker& c, const json& root);
void check_simulation(Checker& c, const json& root, const std::map<std::string, FromDevice>& from_device);
void check_script_writes(Checker& c, const json& root, const std::map<std::string, FromDevice>& from_device);
void check_tag_from(Checker& c, const json& root, const std::map<std::string, FromDevice>& from_device);
// check_screens.cpp
bool bind_writes(const json& w, const std::string& kind, const json& spec);       // does the widget write the tag of this binding
void read_screens(Checker& c, const json& root, const std::string& pj, std::vector<Screen>& screens, std::vector<std::string>* screen_names);
// check_sections.cpp
void check_scripts(Checker& c, const json& root);
void check_alarms(Checker& c, const json& root);
void check_section_values(Checker& c, const json& root);
void check_recipes(Checker& c, const json& root);
void check_screen_saver(Checker& c, const json& root);
void check_usability(Checker& c, const json& root);
void usability_skip(Checker& c, const std::string& where, const json& o);
void check_mqtt_tls(Checker& c, const json& root);          // (check_drivers.cpp)
void check_start_screen(Checker& c, const json& root);
void check_locale(Checker& c, const json& root);
void check_system_language(Checker& c, const json& root);
void check_system_access(Checker& c, const json& root, const std::vector<Screen>& screens);
void check_remote(Checker& c, const json& root);
void check_mail(Checker& c, const json& root);
void check_uploads(Checker& c, const json& root);
void check_scanner(Checker& c, const json& root);
void check_transfers(Checker& c, const json& root);
void check_sound(Checker& c, const json& root);
void check_schedules(Checker& c, const json& root);
// check_screens.cpp
void check_templates(Checker& c, const std::vector<Screen>& screens);
// check_connect.cpp: advice on how the parts are connected (#491)
void check_connectivity(Checker& c, const json& root, const std::vector<Screen>& screens, const std::string& pj);
// check_equipment.cpp: "equipment" of project.json (#491 stage 3; called by check_connectivity). watched: the tags
// the alarms watch; shown_on: screen -> the tags its widgets show; shown_by_code(tag): a script may show it
void check_equipment(Checker& c, const json& equipment, const std::set<std::string>& watched,
                     const std::map<std::string, std::set<std::string>>& shown_on, const std::function<bool(const std::string&)>& shown_by_code);

} // namespace check_detail
} // namespace hml
