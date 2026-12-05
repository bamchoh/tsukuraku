// nlohmann::json plus tolerant accessors (missing keys / wrong types fall back to defaults).
#pragma once
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include "json_safe.hpp"

namespace hml {

using json = nlohmann::json;

// (JSON from outside - parse_json_text: not nested deeper than kMaxJsonDepth; json_text: dump() that does not throw on
// text that is not UTF-8 - is in json_safe.hpp)

// How deep the widgets of a screen may be nested ("children" in "children" ...): building them, laying them out and
// drawing them calls itself once per level.
constexpr int kMaxWidgetDepth = 64;
// True when the "children" under w go deeper than `limit` levels (looks no further than that).
bool children_deeper_than(const json& w, int limit = kMaxWidgetDepth);
// How many widgets a screen and a project may have. Far above what is built by hand or drawn at once (a screen of a
// large project has a few hundred; the "extreme" stress project 150 on each of 60 screens): a file with half a million
// widgets kept `--check` busy for more than a minute and the runtime longer.
constexpr size_t kMaxScreenWidgets = 10000, kMaxProjectWidgets = 100000;
// The widgets under w ("children", all levels; w itself is not counted). Counts no further than `stop_after` + 1.
size_t count_widgets(const json& w, size_t stop_after = kMaxProjectWidgets);

// The device's own settings (project.local.json), to change one section and write it back: {} when there is none.
// A file that cannot be read as an object is first kept as <path>.damaged-<time> (and said in the log): written back,
// its other sections would be lost without a trace - the users and PINs, driver addresses, passwords of the device.
nlohmann::json read_overlay(const std::string& path);

// Child by key, or nullptr when absent or when `o` is not an object.
const json* jget(const json& o, const char* key);
const json* jget(const json* o, const char* key);

std::string                jstr(const json& o, const char* key, const std::string& dflt);
std::optional<std::string> jstr_opt(const json& o, const char* key);
double                     jnum(const json& o, const char* key, double dflt);   // number, bool or numeric string
bool                       jbool(const json& o, const char* key, bool dflt);
bool                       jhas(const json& o, const char* key);

// Scalar to text: strings as-is, numbers in full (util.hpp number_text), booleans as true/false, otherwise "".
std::string jscalar_to_string(const json& v);
double      jscalar_to_number(const json& v, double dflt = 0);

} // namespace hml
