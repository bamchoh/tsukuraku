// nlohmann::json plus tolerant accessors (missing keys / wrong types fall back to defaults).
#pragma once
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace hml {

using json = nlohmann::json;

// The device's own settings (project.local.json), to change one section and write it back: {} when there is none.
// A file that cannot be read as an object is first kept as <path>.damaged-<time> (and said in the log): written back,
// its other sections would be lost without a trace - the users and PINs, driver addresses, passwords of the device.
nlohmann::json read_overlay(const std::string& path);

// JSON that comes from outside the device (a broker, a designer, a file on a USB memory, a file somebody may have
// edited): parsed only when it is no longer than `max_bytes` and nested no deeper than `max_depth` - a value nested
// tens of thousands deep is small on the wire and overflows the stack where it is walked (dump(), copies, recursion).
// Anything else comes back discarded (is_discarded()), as json::parse(text, nullptr, false) does for broken JSON.
// Every json::parse of such data goes through here. (In the header: the designer host uses it without hml_core.)
constexpr int kJsonMaxDepth = 64;
// Is `text` nested no deeper than `max_depth` ([ and { outside strings; with `comments`, outside // and /* */ too)?
inline bool json_depth_ok(const std::string& text, int max_depth, bool comments = false)
{
    int depth = 0;
    const size_t n = text.size();
    for(size_t i = 0; i < n; i++) {
        const char c = text[i];
        if(c == '"') {                                   // a string: to its closing quote (an escaped one does not close it)
            for(i++; i < n && text[i] != '"'; i++) if(text[i] == '\\') i++;
        }
        else if(c == '[' || c == '{') { if(++depth > max_depth) return false; }
        else if(c == ']' || c == '}') { if(depth > 0) depth--; }
        else if(comments && c == '/' && i + 1 < n && text[i + 1] == '/') { while(i < n && text[i] != '\n') i++; }
        else if(comments && c == '/' && i + 1 < n && text[i + 1] == '*') {
            const size_t e = text.find("*/", i + 2);
            if(e == std::string::npos) return true;      // (not closed: the parser refuses it)
            i = e + 1;
        }
    }
    return true;
}

inline json parse_json_bounded(const std::string& text, size_t max_bytes, bool comments = false, int max_depth = kJsonMaxDepth)
{
    if(text.size() > max_bytes || !json_depth_ok(text, max_depth, comments)) return json(json::value_t::discarded);
    return json::parse(text, nullptr, false, comments);
}

// Child by key, or nullptr when absent or when `o` is not an object.
const json* jget(const json& o, const char* key);
const json* jget(const json* o, const char* key);

std::string                jstr(const json& o, const char* key, const std::string& dflt);
std::optional<std::string> jstr_opt(const json& o, const char* key);
double                     jnum(const json& o, const char* key, double dflt);   // number, bool or numeric string
bool                       jbool(const json& o, const char* key, bool dflt);
bool                       jhas(const json& o, const char* key);

// Scalar to text: strings as-is, numbers with %g, booleans as true/false, otherwise "".
std::string jscalar_to_string(const json& v);
double      jscalar_to_number(const json& v, double dflt = 0);

} // namespace hml
