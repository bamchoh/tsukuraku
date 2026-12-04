// JSON that comes from outside - a project's files, the device's own settings, what a peer sends - read and written
// without ending the program. Header only: the designer's host uses it too (it does not link the runtime).
//
//  - Nesting: what walks a JSON value afterwards (the check, the screens, a copy, dump()) calls itself once per level.
//    A file of a few kilobytes nested some thousand deep ended the program with a stack overflow: such a text is not
//    parsed at all (parse_json_text).
//  - Text that is not UTF-8 (a string from a PLC, a card reader, a file): dump() throws there, and from a timer or a
//    driver's thread that ended the program. json_text() writes U+FFFD in place of the bytes.
#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace hml {

// How deep lists and objects may be nested. 200 is far more than a screen needs (kMaxWidgetDepth levels of "children"
// take about 130).
constexpr int kMaxJsonDepth = 200;

// The deepest nesting of [ and { in a JSON text; strings and comments (// and /* */) are skipped as the parser does.
inline int json_text_depth(std::string_view t)
{
    int depth = 0, deepest = 0;
    const size_t n = t.size();
    for(size_t i = 0; i < n; i++) {
        const char c = t[i];
        if(c == '"') {                                           // a string: to its closing quote (\" is not one)
            for(i++; i < n && t[i] != '"'; i++) if(t[i] == '\\') i++;
        }
        else if(c == '/' && i + 1 < n && t[i + 1] == '/') {      // a comment to the end of the line
            for(i += 2; i < n && t[i] != '\n' && t[i] != '\r'; i++) {}
        }
        else if(c == '/' && i + 1 < n && t[i + 1] == '*') {      // a comment to */
            for(i += 2; i < n && !(t[i] == '*' && i + 1 < n && t[i + 1] == '/'); i++) {}
            i++;
        }
        else if(c == '[' || c == '{') { if(++depth > deepest) deepest = depth; }
        else if(c == ']' || c == '}') { if(depth > 0) depth--; }
    }
    return deepest;
}

// "" or why the text is not taken: nested deeper than `limit`
inline std::string json_depth_problem(std::string_view text, int limit = kMaxJsonDepth)
{
    const int d = json_text_depth(text);
    return d > limit ? "lists and objects are nested " + std::to_string(d) + " deep (at most " + std::to_string(limit) + ")" : std::string();
}

// The JSON of a text that comes from a file (comments allowed unless said otherwise), or a discarded value
// (is_discarded()) and *problem: a syntax error, or nested too deep. Never throws.
inline nlohmann::json parse_json_text(const std::string& text, std::string* problem = nullptr, bool comments = true)
{
    if(problem) problem->clear();
    std::string why = json_depth_problem(text);
    if(why.empty()) {
        try { return nlohmann::json::parse(text, nullptr, true, comments); }
        catch(const nlohmann::json::exception& e) { why = std::string("JSON syntax error: ") + e.what(); }
    }
    if(problem) *problem = why;
    return nlohmann::json(nlohmann::json::value_t::discarded);
}

// What a peer sends or what lies in a file somebody else may have written (a broker's message, the device's own
// settings and recipe files, the mail queue, a device's answer to the designer): parsed only when it is no longer than
// `max_bytes` and nested no deeper than `max_depth` - tighter than a project file needs. Anything else comes back
// discarded (is_discarded()), as json::parse(text, nullptr, false) does for broken JSON. Never throws.
// Every json::parse of such data goes through here or through parse_json_text (a test walks the sources).
constexpr int kMaxPeerJsonDepth = 64;
inline nlohmann::json parse_json_bounded(const std::string& text, size_t max_bytes, bool comments = false, int max_depth = kMaxPeerJsonDepth)
{
    if(text.size() > max_bytes || json_text_depth(text) > max_depth) return nlohmann::json(nlohmann::json::value_t::discarded);
    return nlohmann::json::parse(text, nullptr, false, comments);
}

// j as text (dump()); bytes that are not UTF-8 become U+FFFD.
inline std::string json_text(const nlohmann::json& j, int indent = -1)
{
    return j.dump(indent, ' ', false, nlohmann::json::error_handler_t::replace);
}

} // namespace hml
