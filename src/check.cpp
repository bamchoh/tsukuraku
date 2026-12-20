// `hml_runtime --check` (check.hpp): check_project() reads the files of a project and calls the parts of the check
// in their order. Here too: what the project defines (tags, texts, scripts, groups ...) with its misspelled keys,
// and what every part uses - a tag that exists, an "@id" of the texts, a format, a value a tag can hold, an image.
// (The parts of the check: see check_internal.hpp.)
#include <fstream>
#include "check_internal.hpp"
#include "data_transfer.hpp"
#include "alarm.hpp"
#include "driver.hpp"
#include "sys_tags.hpp"
#include "users.hpp"
#include "logdb.hpp"

namespace hml {
inline namespace check_detail {

// What the designer knows (widget types, their keys, style keys, actions ...), generated from its
// schema.js so that both agree.
const json& schema()
{
    static const json s = json::parse(
#include "check_schema.inc"
    );
    return s;
}

const std::set<std::string>& known_keys(const std::string& place)
{
    static const std::map<std::string, std::set<std::string>> all = [] {
        std::map<std::string, std::set<std::string>> m;
        const json& k = schema()["keys"];
        for(auto it = k.begin(); it != k.end(); ++it) m[it.key()] = str_set(it.value());
        // (the four logs: their own keys and those of the database they keep)
        for(const char* log : { "alarms", "data_log", "operation_log", "system_log" }) m[log].insert(m["log_db"].begin(), m["log_db"].end());
        return m;
    }();
    static const std::set<std::string> none;
    auto it = all.find(place);
    return it == all.end() ? none : it->second;
}

const std::set<std::string>* driver_known_keys(const std::string& type, const std::string& table)
{
    static const std::map<std::string, std::set<std::string>> all = [] {
        std::map<std::string, std::set<std::string>> m;
        const json& d = schema()["drivers"];
        for(auto it = d.begin(); it != d.end(); ++it) {
            m[it.key()] = str_set(it.value()["keys"]);
            const json& t = it.value()["tables"];
            for(auto row = t.begin(); row != t.end(); ++row) m[it.key() + "/" + row.key()] = str_set(row.value());
        }
        return m;
    }();
    auto it = all.find(table.empty() ? type : type + "/" + table);
    return it == all.end() ? nullptr : &it->second;
}

void Checker::unknown_keys(const std::string& where, const json& o, const std::set<std::string>& known, const std::string& what)
{
    if(!o.is_object()) return;
    for(auto k = o.begin(); k != o.end(); ++k)
        if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key()))
            add(where, (what.empty() ? "" : what + ": ") + "unknown key \"" + k.key() + "\" (ignored by the runtime)");
}

std::set<std::string> str_set(const json& arr)
{
    std::set<std::string> out;
    if(arr.is_array()) for(const json& v : arr) if(v.is_string()) out.insert(v.get<std::string>());
    return out;
}

// ================================================================ the table's values (check_schema.inc "values")

namespace {
// what a key takes at a place: its entry of "values", or null
const json* value_spec(const std::string& place, const std::string& key)
{
    const json& all = schema()["values"];
    auto p = all.find(place);
    if(p == all.end()) return nullptr;
    auto k = p->find(key);
    return k == p->end() ? nullptr : &*k;
}
// "1 .. 500", "10 or more", "at most 60"
std::string range_text(const json& lo, const json& hi)
{
    if(lo.is_number() && hi.is_number()) return number_text(lo.get<double>()) + " .. " + number_text(hi.get<double>());
    if(lo.is_number()) return number_text(lo.get<double>()) + " or more";
    if(hi.is_number()) return "at most " + number_text(hi.get<double>());
    return "";
}
// The official spelling of v ("" when v is one, or is unknown); alias: v is another name (not another case)
std::string official_of(const json& s, const std::string& v, bool& alias)
{
    alias = false;
    const json* o = jget(s, "o");
    if(!o || !o->is_array()) return "";
    for(const json& x : *o) if(x.is_string() && x.get<std::string>() == v && !v.empty()) return "";
    const bool nocase = jbool(s, "nocase", false);
    if(const json* al = jget(s, "alias"); al && al->is_object())
        for(auto a = al->begin(); a != al->end(); ++a)
            if(a.key() == v || (nocase && iequals(a.key(), v))) { alias = true; return a.value().get<std::string>(); }
    if(nocase) for(const json& x : *o) if(x.is_string() && !x.get<std::string>().empty() && iequals(x.get<std::string>(), v)) return x.get<std::string>();
    return "";
}
} // namespace

} // namespace check_detail

json official_spellings(json p)
{
    // as the designer's Save writes it (model_project.js officialSpellings): the same table, the same places
    const json& values = schema()["values"];
    const json& keys = schema()["keys"];
    auto fix = [&](const std::string& place, json& o) {
        if(!o.is_object()) return;
        auto S = values.find(place);
        if(S == values.end()) return;
        for(auto it = S->begin(); it != S->end(); ++it) {
            const json& sp = it.value();
            if(!sp.contains("o") || !(sp.contains("alias") || jbool(sp, "nocase", false)) || !o.contains(it.key())) continue;
            auto one = [&](const std::string& w) { bool alias = false; const std::string to = official_of(sp, w, alias); return to.empty() ? w : to; };
            json& v = o[it.key()];
            if(jbool(sp, "list", false) && v.is_string()) {
                // ("mon,Tue sat": each word, the commas and spaces kept)
                const std::string in = v.get<std::string>();
                std::string out, word;
                for(char c : in + ' ') {
                    if(c == ' ' || c == ',') { if(!word.empty()) out += one(word); word.clear(); out += c; }
                    else word += c;
                }
                out.pop_back();
                v = out;
            }
            else if(jbool(sp, "list", false) && v.is_array()) { for(json& w : v) if(w.is_string()) w = one(w.get<std::string>()); }
            else if(v.is_string()) v = one(v.get<std::string>());
        }
    };
    // "a.b": the key b of the section a, or of each of its entries
    std::function<void(json&, const std::vector<std::string>&, size_t, const std::string&)> at = [&](json& o, const std::vector<std::string>& path, size_t i, const std::string& place) {
        if(o.is_array()) { for(json& x : o) at(x, path, i, place); return; }
        if(!o.is_object()) return;
        if(i == path.size()) { fix(place, o); return; }
        if(o.contains(path[i])) at(o[path[i]], path, i + 1, place);
    };
    if(!p.is_object()) return p;
    for(auto it = values.begin(); it != values.end(); ++it) {
        const std::string& place = it.key();
        if(place.rfind("drv:", 0) == 0 || place.rfind("widget", 0) == 0 || !keys.contains(place)) continue;
        std::vector<std::string> path;
        std::string part;
        for(char c : place + '.') { if(c == '.') { path.push_back(part); part.clear(); } else part += c; }
        at(p, path, 0, place);
    }
    if(json* dl = p.contains("drivers") ? &p["drivers"] : nullptr; dl && dl->is_array())
        for(json& d : *dl) {
            if(!d.is_object()) continue;
            // (another name of a type: the official one, and the old one kept as the driver's name)
            const json& da = schema()["driver_alias"];
            if(const json* t = jget(d, "type"); t && t->is_string() && da.contains(t->get<std::string>()) && (!d.contains("name") || d["name"].is_string())) {
                const std::string old = t->get<std::string>();
                d["type"] = da[old];
                if(!d.contains("name")) d["name"] = old;
            }
            const std::string type = jstr(d, "type", "");
            const json& drv = schema()["drivers"];
            if(!drv.contains(type)) continue;
            fix("drv:" + type, d);
            const json& tables = drv[type]["tables"];
            for(auto t = tables.begin(); t != tables.end(); ++t)
                if(d.contains(t.key()) && d[t.key()].is_array()) for(json& r : d[t.key()]) fix("drv:" + type + "." + t.key(), r);
        }
    return p;
}

inline namespace check_detail {

std::string Checker::table_value(const std::string& place, const std::string& key, const std::string& v)
{
    const json* s = value_spec(place, key);
    bool alias = false;
    const std::string to = s ? official_of(*s, v, alias) : "";
    return to.empty() ? v : to;
}

void Checker::check_values(const std::string& where, const json& o, const std::string& place, const std::string& what, bool numbers)
{
    if(!o.is_object()) return;
    const json& all = schema()["values"];
    auto pit = all.find(place);
    if(pit == all.end()) return;
    const json& S = *pit;
    const std::string pre = what.empty() ? "" : what + ": ";
    auto q = [](const json& v) { return v.is_string() ? "\"" + v.get<std::string>() + "\"" : json_text(v); };
    for(auto it = o.begin(); it != o.end(); ++it) {
        const std::string& k = it.key();
        auto sit = S.find(k);
        if(sit == S.end()) continue;
        const json& s = *sit;
        const json& v = it.value();
        const bool ranged = s.contains("min") || s.contains("max");
        if(!numbers && ranged) continue;
        // (only while another key has one of these values: "interval_ms" of a script with "trigger": "interval")
        if(const json* when = jget(s, "when"); when && when->is_object()) {
            bool on = true;
            for(auto w = when->begin(); w != when->end() && on; ++w) {
                json sibling;
                if(const json* sv = jget(o, w.key().c_str()); sv && sv->is_string()) sibling = *sv;
                else if(auto ss = S.find(w.key()); ss != S.end() && ss->contains("d")) sibling = (*ss)["d"];
                on = std::find(w.value().begin(), w.value().end(), sibling) != w.value().end();
            }
            if(!on) continue;
        }
        const std::string how = jstr(s, "out", "");          // (what a value outside is: "problem" or "advice")
        auto say = [&](const std::string& text, bool advice) { if(advice) advise(where, pre + text); else add(where, pre + text); };
        // ---- one of the values (or a list of them: the days of a schedule)
        if(const json* ov = jget(s, "o"); ov && ov->is_array() && !ranged) {
            std::string list;
            bool empty_ok = false;
            for(const json& x : *ov) {
                const std::string t = x.is_string() ? x.get<std::string>() : x.dump();
                if(t.empty()) { empty_ok = true; continue; }
                list += (list.empty() ? "" : ", ") + t;
            }
            std::vector<json> words;
            if(jbool(s, "list", false) && v.is_string()) {
                std::string word;
                for(char ch : v.get<std::string>() + " ") {
                    if(ch == ' ' || ch == ',') { if(!word.empty()) words.push_back(word); word.clear(); }
                    else word += ch;
                }
            }
            else if(jbool(s, "list", false) && v.is_array()) words.assign(v.begin(), v.end());
            else words.push_back(v);
            for(const json& w : words) {
                if(w.is_string()) {
                    const std::string ws = w.get<std::string>();
                    if(ws.empty() ? empty_ok : std::any_of(ov->begin(), ov->end(), [&](const json& x) { return x.is_string() && x.get<std::string>() == ws; })) continue;
                    bool alias = false;
                    if(const std::string to = official_of(s, ws, alias); !to.empty()) {
                        say(k + " " + q(w) + ": write \"" + to + "\" (" + (alias ? "another name of it" : "the same for the device") + ")", true);
                        continue;
                    }
                }
                // (no text at all - a number, true: the runtime takes its default, as for a key that is not there)
                if(!w.is_string() && !how.empty() && s.contains("d")) { say(k + " " + q(w) + " is not one of " + list + " - the device uses " + q(s["d"]), true); continue; }
                if(how == "problem") say(k + " " + q(w) + " is not one of " + list + (s.contains("note") ? " (" + jstr(s, "note", "") + ")" : ""), false);
                else if(how == "advice") say(k + " " + q(w) + " is not one of " + list + (s.contains("d") ? " - the device uses " + q(s["d"]) : ""), true);
            }
            continue;
        }
        // ---- a number in its range
        const bool whole = jbool(s, "whole", false);
        if(how.empty() || (!ranged && !whole)) continue;
        const json lo = s.value("min", json()), hi = s.value("max", json());
        const json* ok = jget(s, "ok");
        const bool hard = (ok && ok->is_array() && ok->size() == 2) || how == "problem";
        const std::string range = range_text(lo, hi) + (whole ? " (a whole number)" : "");
        // a value that is no number: where --check refused it before the table (a problem range, "ok") it is a problem,
        // unless the key is "loose"; elsewhere it is read as the runtime reads it (jnum: true 1, a text as atof, anything
        // else the default) and checked as that number
        double x = 0;
        if(v.is_number()) x = v.get<double>();
        else if(hard && !jbool(s, "loose", false)) { say(k + " " + q(v) + " is not a number (" + range + ")", false); continue; }
        else if(v.is_boolean() || v.is_string()) x = jscalar_to_number(v, 0);
        else { if(s.contains("d")) say(k + " " + q(v) + " is not a number - the device uses " + q(s["d"]), true); continue; }
        const std::string shown = v.is_number() ? number_text(x) : q(v);
        if(const json* off = jget(s, "off"); off && off->is_number() && off->get<double>() == x) continue;
        const double a = lo.is_number() ? lo.get<double>() : -INFINITY, b = hi.is_number() ? hi.get<double>() : INFINITY;
        if(hard) {
            const json klo = ok ? (*ok)[0] : lo, khi = ok ? (*ok)[1] : hi;
            if((klo.is_number() && x < klo.get<double>()) || (khi.is_number() && x > khi.get<double>()) || (how == "problem" && whole && x != std::floor(x))) {
                say(k + " " + shown + ": " + (ok ? range_text(klo, khi) : range), false);
                continue;
            }
        }
        if(x < a || x > b || (whole && x != std::floor(x)))
            say(k + " " + shown + ": " + range + " - the device uses " + number_text(std::clamp(whole ? std::trunc(x) : x, a, b)), true);
    }
}

// ================================================================ what every part uses

// The JSON of a file, or null (and a problem).
json Checker::read(const std::string& rel)
{
    std::string err;
    auto text = read_file((dir / fs::u8path(rel)).generic_u8string(), 16u << 20, &err);
    if(!text) { out.push_back({ rel, "", "cannot be read (" + err + ")" }); return nullptr; }
    // (nested deeper than kMaxJsonDepth: not read - the check itself walks the JSON level by level)
    std::string why;
    json j = parse_json_text(*text, &why);
    if(!j.is_discarded()) return j;
    out.push_back({ rel, "", why });
    return nullptr;
}

// a file the project names is inside its folder (project_files.hpp): nothing else is looked at, here or by the runtime
bool Checker::inside(const std::string& name) { return project_rel_path(name); }

bool Checker::tag_ok(const std::string& t, const std::string& where, const std::string& what, bool writes)
{
    if(tags.count(t)) return true;
    if(t.rfind("sys.", 0) != 0) return false;
    sys_uses.push_back({ file, where, what, t, writes });
    return true;
}
void Checker::need_tag(const std::string& where, const std::string& what, const json& v, bool writes)
{
    if(!v.is_string()) return;
    const std::string t = v.get<std::string>();
    if(t.empty()) add(where, what + ": no tag");
    else if(!tag_ok(t, where, what, writes)) add(where, what + ": unknown tag \"" + t + "\"");
}
// "@id" must be an id of "texts" (when the project has texts)
void Checker::text_id(const std::string& where, const std::string& key, const json& v)
{
    if(!has_texts || !v.is_string()) return;
    const std::string s = v.get<std::string>();
    if(s.size() < 2 || s[0] != '@' || s[1] == '@' || s.find("${") != std::string::npos) return;   // ("@${id}": made by the template)
    if(!texts.count(s.substr(1))) add(where, key + ": \"" + s + "\" is not an id of \"texts\" (it is shown as it is)");
}

// A printf format of a binding: one conversion (the value), no %n; a width that fits a screen.
// Empty when it is fine. (Two conversions showed the second as it was written; %n and %c nothing;
// "%10000d" made a label wider than any screen.)
std::string Checker::format_problem(const std::string& f)
{
    int conversions = 0;
    for(size_t i = 0; i < f.size(); i++) {
        if(f[i] != '%') continue;
        if(i + 1 < f.size() && f[i + 1] == '%') { i++; continue; }
        size_t j = i + 1;
        while(j < f.size() && std::strchr("-+ 0#'", f[j])) j++;
        size_t w0 = j;
        while(j < f.size() && std::isdigit(static_cast<unsigned char>(f[j]))) j++;
        if(j > w0 && std::atoi(f.substr(w0, j - w0).c_str()) > 64) return "a width of " + f.substr(w0, j - w0) + " is wider than any screen";
        if(j < f.size() && f[j] == '.') { j++; while(j < f.size() && std::isdigit(static_cast<unsigned char>(f[j]))) j++; }
        while(j < f.size() && std::strchr("hlLqjzt", f[j])) j++;
        if(j >= f.size()) return "a % with no conversion at the end (write %% for a percent sign)";
        const char conv = f[j];
        if(conv == 'n') return "%n is not a conversion that shows a value";
        if(!std::strchr("diouxXeEfFgGaAsc", conv)) return std::string("%") + conv + " is not a conversion (write %% for a percent sign)";
        if(conv == 'c') return "%c shows a character code, not the value (use %d)";
        conversions++;
        i = j;
    }
    if(conversions > 1) return "more than one conversion: only the first gets the value (the others are shown as written)";
    return "";
}
void Checker::check_format(const std::string& where, const std::string& what, const json* f)
{
    if(!f || !f->is_string()) return;
    if(const std::string p = format_problem(f->get<std::string>()); !p.empty()) add(where, what + ": \"" + f->get<std::string>() + "\": " + p);
}
// a value written to a tag ("set", a popup's "set"): what the tag can hold
void Checker::check_value_for(const std::string& where, const std::string& what, const std::string& tag, const json& v, bool written_as_it_is)
{
    auto t = tag_types.find(tag);
    if(t == tag_types.end()) return;
    const std::string& type = t->second;
    auto num_text = [](const std::string& s) { char* e = nullptr; std::strtod(s.c_str(), &e); return !s.empty() && e && *e == 0; };
    if(type == "int" || type == "float") {
        if(v.is_boolean() || (v.is_string() && !num_text(v.get<std::string>())) || v.is_structured())
            add(where, what + ": " + v.dump() + " is not a number (\"" + tag + "\" is " + type + ")");
        else if(written_as_it_is && (v.is_number() || v.is_string())) {
            // A constant the tag does not take as it is written - outside its min / max, a fraction for an int tag: the
            // device does not write it (write_tag; it wrote the nearest limit, the rounded number, without a word - review 4).
            const double n = v.is_number() ? v.get<double>() : std::strtod(v.get<std::string>().c_str(), nullptr);
            if(auto r = tag_range.find(tag); r != tag_range.end() && (n < r->second.first || n > r->second.second))
                add(where, what + ": " + v.dump() + " is outside the limits of \"" + tag + "\" (" + number_text(r->second.first) + " .. " + number_text(r->second.second) + "): it is not written");
            else if(type == "int" && std::isfinite(n) && n != std::floor(n))
                add(where, what + ": " + v.dump() + " has a fraction, \"" + tag + "\" is int: it is not written");
        }
    }
    else if(type == "bool") {
        const bool ok = v.is_boolean() || (v.is_number() && (v.get<double>() == 0 || v.get<double>() == 1))
                     || (v.is_string() && (v == "true" || v == "false" || v == "on" || v == "off" || v == "1" || v == "0"));
        if(!ok) add(where, what + ": " + v.dump() + " is not true or false (\"" + tag + "\" is bool)");
    }
}

// an image of the project: a file in its folder (the runtime shows nothing else)
void Checker::need_image(const std::string& where, const std::string& what, const std::string& src)
{
    if(src.empty()) return;
    std::string n = src;
    for(char& ch : n) if(ch == '\\') ch = '/';
    std::error_code ec;
    bool device = false;                                     // (a device of Windows: "nul.png", "aux/x.png")
    for(size_t at = 0; !device && at <= n.size(); ) {
        const size_t end = std::min(n.find('/', at), n.size());
        device = windows_device_name(n.substr(at, end - at));
        at = end + 1;
    }
    if(device) add(where, what + ": \"" + src + "\" is the name of a device on Windows, not of a file (not shown)");
    else if(n[0] == '/' || (n.size() > 1 && n[1] == ':') || n == ".." || n.rfind("../", 0) == 0 || n.find("/../") != std::string::npos)
        add(where, what + ": \"" + src + "\" is outside the project folder (not shown)");
    else if(!fs::is_regular_file(dir / fs::u8path(n), ec)) add(where, what + ": no file \"" + src + "\"");
    else {
        std::string ext = fs::u8path(n).extension().generic_u8string();
        for(char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if(ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".bmp" && ext != ".gif" && ext != ".svg") add(where, what + ": \"" + src + "\" is not a PNG, JPEG, BMP, GIF or SVG");
        else if(ext == ".svg") {
            // LVGL takes a file for an SVG by its name ending in ".svg" (small letters) and its first bytes ("<svg" or
            // "<?xml": no byte order mark, no comment before), and reads its size from the <svg> tag within the first
            // 512 bytes (lv_svg_decoder.c); anything else is not shown (#690)
            const std::string name = fs::u8path(n).extension().generic_u8string();
            std::ifstream f(dir / fs::u8path(n), std::ios::binary);
            std::string head(512, '\0');
            f.read(&head[0], 512);
            head.resize(static_cast<size_t>(f.gcount()));
            if(name != ".svg") add(where, what + ": \"" + src + "\": an SVG is shown only when its name ends in \".svg\" in small letters");
            else if(head.rfind("<svg", 0) != 0 && head.rfind("<?xml", 0) != 0)
                add(where, what + ": \"" + src + "\" is not shown: an SVG must begin with \"<svg\" or \"<?xml\" (no byte order mark, no comment or space before)");
            else if(const size_t at = head.find("<svg"); at == std::string::npos || head.find('>', at) == std::string::npos)
                add(where, what + ": \"" + src + "\": its <svg ...> tag does not end within the first 512 bytes, so its size is not read (move comments and long metadata after it)");
        }
    }
}

// ================================================================ what the project defines

// ---- what the project defines
void check_definitions(Checker& c, const json& root)
{
    if(const json* tl = jget(root, "tags"); tl && tl->is_array()) {
        for(const json& t : *tl) {
            const std::string n = t.is_string() ? t.get<std::string>() : jstr(t, "name", "");
            if(n.empty()) c.add("tags", "a tag without a name");
            else if(!c.tags.insert(n).second) c.add("tags", "tag \"" + n + "\" is defined twice");
            else if(!hml_tag_name_ok(n)) c.add("tags", "tag \"" + n + "\": a tag name is letters, digits and _ (" + (n.find('.') != std::string::npos
                                               ? std::string("a dot is for the runtime's sys. tags, and a script cannot write tag.a.b") : std::string("it starts with a letter or _")) + "): rename it");
            else {
                c.tag_types[n] = t.is_object() ? jstr(t, "type", "float") : "float";
                if(t.is_object() && jstr(t, "type", "") == "float") c.float_said.insert(n);
                if(t.is_object() && (t.contains("min") || t.contains("max")))
                    c.tag_range[n] = { jnum(t, "min", -1e300), jnum(t, "max", 1e300) };
            }
        }
    }
    // ---- misspelled keys (review 3 MD1 / FR3): "flood_cout", "mni" ... were taken silently by the sections below.
    // (A key that starts with "_" is a note. The keys of the other sections are looked at where those are checked.)
    {
        // (which keys a place has: known_keys - one table, the designer's schema.js "projectKeys")
        auto unknown = [&c](const std::string& where, const json& o, const std::set<std::string>& known) { c.unknown_keys(where, o, known); };
        auto rows = [&c](const std::string& where, const json* list, const char* place) {
            if(list && list->is_array()) for(size_t i = 0; i < list->size(); i++) c.unknown_keys(where + "[" + std::to_string(i) + "]", (*list)[i], place);
        };
        // (the sections are one table, with what each means for the fingerprint of a project: access.hpp)
        static const std::set<std::string> top = [] { std::set<std::string> t; for(const SectionInfo& s : project_sections()) t.insert(s.name); return t; }();
        unknown("", root, top);
        if(const json* m = jget(root, "comm_warning_reopen_min"); m && !(m->is_number() && m->get<double>() >= 0))
            c.add("comm_warning_reopen_min", "minutes, 0 or more (after that time the \"No connection\" badge an operator folded opens again; 0 = only when something new goes wrong)");
        // the sections that are one object with nothing of their own to check beside their keys (the others: where
        // they are checked - check_sections.cpp, check_drivers.cpp)
        for(const char* place : { "display", "theme", "font", "alarms", "data_log", "operation_log", "system_log", "recipes", "key_management", "simulation" })
            if(const json* s = jget(root, place)) c.unknown_keys(place, *s, place);
        if(const json* s = jget(root, "display"); s && s->is_object()) if(const json* t = jget(*s, "touch")) c.unknown_keys("display.touch", *t, "display.touch");
        if(const json* s = jget(root, "data_log"); s && s->is_object()) rows("data_log.groups", jget(*s, "groups"), "data_log.groups");
        // (a script named by its place and name: "scripts[2] (reset)")
        if(const json* sc = jget(root, "scripts"); sc && sc->is_array())
            for(size_t i = 0; i < sc->size(); i++)
                if((*sc)[i].is_object()) c.unknown_keys("scripts[" + std::to_string(i) + "] (" + jstr((*sc)[i], "name", "?") + ")", (*sc)[i], "scripts");
        if(const json* rc = jget(root, "recipes"); rc && rc->is_object())
            if(const json* books = jget(*rc, "books"); books && books->is_array())
                for(size_t i = 0; i < books->size(); i++) {
                    const json& b = (*books)[i];
                    if(!b.is_object()) continue;
                    const std::string where = "recipes.books[" + std::to_string(i) + "] (" + jstr(b, "name", "?") + ")";
                    c.unknown_keys(where, b, "recipes.books");
                    rows(where + ": items", jget(b, "items"), "recipes.books.items");          // (an item may be just the tag's name)
                    rows(where + ": recipes", jget(b, "recipes"), "recipes.books.recipes");
                }
        // (a log that forgets at once: "max_rows": 1 for the operation log left no trail of who did what)
        for(const char* log : { "alarms", "data_log", "operation_log", "system_log" })
            if(const json* s = jget(root, log); s && s->is_object()) {
                std::string few;
                log_max_rows(*s, 100000, &few);
                if(!few.empty()) c.add(log, few);
            }
        if(const json* s = jget(root, "users")) {
            // (the keys that decide who may do what are one table: access.hpp - a key added here is compared at an install)
            auto keys = [](const char* section) { const std::vector<std::string> k = access_keys_of(section); return std::set<std::string>(k.begin(), k.end()); };
            unknown("users", *s, keys("users"));
            if(const json* l = jget(*s, "list"); l && l->is_array())
                for(size_t i = 0; i < l->size(); i++) {
                    const json& u = (*l)[i];
                    const std::string where = "users.list[" + std::to_string(i) + "]" + (u.is_object() ? " (" + jstr(u, "name", "?") + ")" : "");
                    unknown("users.list[" + std::to_string(i) + "]", u, keys("users.list"));
                    // A PIN or a card number in the clear (review 5 SEC6): the file - and every .hmlproj made of it, every
                    // copy on a device - gives it to whoever reads it. Not wrong (a demo, a first draft): said.
                    if(!u.is_object()) continue;
                    // A PIN that is guessed first - "0000", "1234", three digits (review 5, MD5: the skill's own example had
                    // "0000" for the administrator, and every project made from it shipped that). Said as advice, not a
                    // problem: a device does not install a project with problems, and the projects made from the examples
                    // of 0.9.1 and before ("1111") would not deploy any more. "pin_temporary": true says that the PIN is a
                    // first one to be changed on the device.
                    if(const json* pin = jget(u, "pin"); pin && pin->is_string() && jstr(u, "pin_hash", "").empty()) {
                        const std::string weak = Users::weak_pin(pin->get<std::string>());
                        if(!weak.empty() && !jbool(u, "pin_temporary", false))
                            c.advise(where, "the PIN is one that is tried first (" + weak + "): choose another one - or, for a first PIN that is changed on the device before the "
                                            "machine is used (System > Users), say so with \"pin_temporary\": true");
                        else if(jbool(u, "pin_temporary", false))
                            c.advise(where, "\"pin_temporary\": the PIN is a first one" + (weak.empty() ? std::string() : " (" + weak + ")") + ": change it on the device (System > Users) before the machine is used");
                    }
                    if(u.contains("pin") && jstr(u, "pin_hash", "").empty())
                        c.advise(where, "\"pin\" is written in the clear: whoever gets project.json or a .hmlproj of it reads the PIN. Type the PIN in the designer (Users) or set it on the device (System > Users): only \"pin_hash\" is kept then");
                    if(u.contains("card") && jstr(u, "card_hash", "").empty())
                        c.advise(where, "\"card\" is written in the clear: whoever gets project.json or a .hmlproj of it reads the card's number. Register the card on the device (System > Users > Register card): only \"card_hash\" is kept then");
                }
        }
        if(const json* tl = jget(root, "tags"); tl && tl->is_array())
            for(size_t i = 0; i < tl->size(); i++) {
                const json& t = (*tl)[i];
                if(!t.is_object()) continue;
                const std::string where = "tags[" + std::to_string(i) + "] (" + jstr(t, "name", "?") + ")";
                c.unknown_keys(where, t, "tags");
                // (an unknown type was taken as float without a word)
                static const char* const types[]{ "bool", "boolean", "int", "integer", "float", "real", "number", "string", "text" };
                if(const json* ty = jget(t, "type");
                   ty && (!ty->is_string() || std::none_of(std::begin(types), std::end(types), [ty](const char* n) { return iequals(ty->get<std::string>(), n); })))
                    c.add(where, "type " + ty->dump() + " is not bool, int, float or string (it is taken as float)");
            }
    }
    c.languages = str_set(root.value("languages", json::array()));
    if(const json* tx = jget(root, "texts"); tx && tx->is_object()) {
        c.has_texts = true;
        for(auto it = tx->begin(); it != tx->end(); ++it) c.texts.insert(it.key());
    }
    if(const json* sc = jget(root, "scripts"); sc && sc->is_array()) for(const json& s : *sc) c.scripts.insert(jstr(s, "name", ""));
    if(const json* dl = jget(root, "data_log")) if(const json* gs = jget(*dl, "groups"); gs && gs->is_array())
        for(const json& g : *gs) c.groups[jstr(g, "name", "")] = str_set(g.value("tags", json::array()));
    if(const json* rc = jget(root, "recipes")) if(const json* bs = jget(*rc, "books"); bs && bs->is_array())
        for(const json& b : *bs) c.books.insert(jstr(b, "name", ""));
    // ("alarms": {} is enough: the runtime's own alarms - "No connection: <driver>" - are there without "items")
    if(const json* al = jget(root, "alarms")) c.has_alarms = al->is_object();
    if(const json* us = jget(root, "users")) c.has_users = us->is_object() && jbool(*us, "enabled", true);
    // (the tags a write of goes to a PLC, as the runtime gives Tag::write_driver - #453: a field on one is advised)
    for(const TagDevice& d : tag_devices(jget(root, "drivers"))) {
        if(d.writes) c.device_tags.insert(d.tag);
        // (inc / dec / toggle read the device first - one that does not read the tag back, or a broker's value, cannot: #531)
        if(!d.writes) c.no_rmw_tags[d.tag] = "its value comes from an MQTT broker (subscribe) and nothing writes it to a device";
        else if(!d.reads) c.no_rmw_tags[d.tag] = "its row of \"" + d.driver + "\" is write only (\"wo\"): the device does not read it back";
    }
    for(const char* n : { "system", "operation" })
        if(const json* sec = jget(root, (std::string(n) + "_log").c_str()); sec && sec->is_object() && jbool(*sec, "enabled", true)) c.log_sections.insert(n);
    if(const json* f = jget(root, "font")) {
        const std::string ff = jstr(*f, "file", "");
        std::error_code ec;
        if(!ff.empty() && c.inside(ff) && !fs::is_regular_file(c.dir / fs::u8path(ff), ec)) c.add("font", "no file \"" + ff + "\"");
    }
    check_files_and_display(c, root);
}

// ---- the files the project names, the size of the display
void check_files_and_display(Checker& c, const json& root)
{
    // A name that is not inside the project folder is not used by the runtime (an absolute path, "..", a share of
    // another PC): said here for every key that names a file. (A script: check_scripts says it.)
    for(const ProjectFileKey& k : project_file_keys(root))
        if(k.where.rfind("scripts[", 0) != 0 && !c.inside(k.name))
            c.add(k.where, "\"" + k.name + "\" is not a file inside the project folder (no absolute path, no \"..\"): it is not used");
    // two logs in one file: each makes its own tables there and thins "its" file out
    {
        static const std::pair<const char*, const char*> logs[]{ { "system_log", "logs/system.db" }, { "data_log", "logs/data.db" },
                                                                 { "alarms", "logs/alarm.db" }, { "operation_log", "logs/operation.db" } };
        std::map<std::string, std::string> seen;                 // the file (as Windows compares names) -> the section
        for(const auto& [section, dflt] : logs) {
            const json* s = jget(root, section);
            if(!s || !s->is_object()) continue;
            std::string rel = jstr(*s, "path", dflt), norm;
            if(!project_rel_path(rel, &norm)) norm = dflt;       // (the runtime then uses its default)
            std::transform(norm.begin(), norm.end(), norm.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            auto [it, fresh] = seen.emplace(norm, section);
            if(!fresh) c.add(section, "path: \"" + rel + "\" is also the file of \"" + it->second + "\": each log needs a file of its own");
        }
    }
    // the size of the display: the runtime does not start a project outside 1 .. 8192
    if(const json* d = jget(root, "display"); d && d->is_object())
        for(const char* k : { "width", "height" })
            if(const json* v = jget(*d, k)) {
                const double n = jscalar_to_number(*v, -1);
                if(!(n >= 1 && n <= 8192) || n != std::floor(n)) c.add("display", std::string(k) + ": " + json_text(*v) + " is not a whole number 1 .. 8192 (the project is not started)");
            }
}

} // namespace check_detail

// ================================================================ the check

// How long a small device takes to open a screen, from what it holds - measured on a Raspberry Pi 4 (64 bit, Release;
// issue 424, after the time stopped growing with the square of the number): a screen of 9900 labels, bars and LEDs
// opens in 1.1 s, of 9900 labels that are all seen on 1920x1080 in 1.4 s - about 0.1 ms a widget; 4000 numeric
// displays or 4000 meters take 2.0 s - about 0.5 ms each (a text area and a scale are several LVGL objects).
// `--check` says so from 2 s on. That is not a limit: the screen is built and works.
// The numbers and the types that count as heavy are "openCost" of the designer's schema.js (check_schema.inc): its
// list of problems says the same of the same screen.
struct OpenCost {
    double widget_ms, heavy_ms, slow_ms;
    std::set<std::string> heavy;
    double cell_ms;                       // a cell of a "table": the widget is one, at its limits it is 64 000 texts (review 5 PCP5)
    size_t table_rows, table_columns;     // what a table shows at most (table_view.cpp)
};

static const OpenCost& open_cost()
{
    static const OpenCost cost = [] {
        const json& o = schema()["open_cost"];
        return OpenCost{ o["widget_ms"].get<double>(), o["heavy_ms"].get<double>(), o["slow_ms"].get<double>(), str_set(o["heavy"]),
                         o["cell_ms"].get<double>(), o["table_rows"].get<size_t>(), o["table_columns"].get<size_t>() };
    }();
    return cost;
}

static size_t count_heavy_widgets(const json& w)
{
    size_t n = 0;
    const json* ch = jget(w, "children");
    if(!ch || !ch->is_array()) return 0;
    for(const json& c : *ch) {
        if(!c.is_object()) continue;
        std::string type = jstr(c, "type", "");
        std::transform(type.begin(), type.end(), type.begin(), [](unsigned char x) { return static_cast<char>(std::tolower(x)); });
        if(open_cost().heavy.count(type)) n++;
        n += count_heavy_widgets(c);
    }
    return n;
}

// The cells of the tables below w, as the runtime shows them (and the designer counts them: openCost of model_problems.js).
static size_t count_table_cells(const json& w)
{
    size_t n = 0;
    const json* ch = jget(w, "children");
    if(!ch || !ch->is_array()) return 0;
    for(const json& c : *ch) {
        if(!c.is_object()) continue;
        std::string type = jstr(c, "type", "");
        std::transform(type.begin(), type.end(), type.begin(), [](unsigned char x) { return static_cast<char>(std::tolower(x)); });
        if(const json* rows = jget(c, "rows"); type == "table" && rows && rows->is_array()) {
            const size_t shown = std::min(rows->size(), open_cost().table_rows);
            const json* columns = jget(c, "columns");
            size_t cols = columns && columns->is_array() ? columns->size() : 0;
            for(size_t r = 0; r < shown; r++) if((*rows)[r].is_array()) cols = std::max(cols, (*rows)[r].size());
            const json* header = jget(c, "header");
            n += (shown + (header && header->is_boolean() && !header->get<bool>() ? 0 : 1)) * std::min(cols, open_cost().table_columns);
        }
        n += count_table_cells(c);
    }
    return n;
}

std::vector<CheckProblem> check_project(const std::string& path, std::vector<std::string>* screen_names, std::vector<SysTagUse>* sys_uses, std::vector<CheckProblem>* advice)
{
    Checker c;
    // (whatever way the check ends: what it had to say beside the problems is handed on)
    struct Hand { Checker& c; std::vector<CheckProblem>* to; ~Hand() { if(to) *to = c.advice; } } hand{ c, advice };
    const fs::path file = fs::u8path(path);
    c.dir = file.parent_path();
    const std::string pj = file.filename().generic_u8string();
    json root = c.read(pj);
    if(root.is_null()) return c.out;
    c.file = pj;
    if(!root.is_object()) { c.add("", "not an object"); return c.out; }

    check_definitions(c, root);
    check_text_ids(c, root);
    check_recipe_books(c, root);

    // the drivers
    check_driver_tags(c, root);
    check_opcua_server(c, root);
    check_mqtt_messages(c, root);
    check_driver_settings(c, root);
    std::map<std::string, FromDevice> from_device;               // tag -> the row of a device driver that reads it
    check_driver_maps(c, root, from_device);
    check_tag_devices(c, root);
    check_simulation(c, root, from_device);
    check_script_writes(c, root, from_device);
    check_tag_from(c, root, from_device);

    // the screens are read first (their names are needed for goto / popup), and looked at last
    std::vector<Screen> screens;
    read_screens(c, root, pj, screens, screen_names);
    // (a screen, a project with more widgets than anybody draws: said, and its widgets are not looked at by any part
    // below - half a million of them took more than a minute)
    {
        // What is BUILT counts: the widgets of a screen and those of its "template" - and of the template's template -
        // which the runtime builds into every screen that uses it (Ui::template_layers: the chain ends at a template
        // that is not there, is a popup, was already taken, or after 8). They were not counted: 27 000 widgets a
        // screen passed with "no problems" (review 5, FR12).
        std::map<std::string, const Screen*> by_name;
        for(const Screen& s : screens) if(s.def.is_object()) by_name.emplace(jstr(s.def, "name", ""), &s);
        struct Built { size_t own = 0, widgets = 0, heavy = 0, cells = 0; };
        std::vector<Built> built(screens.size());
        for(size_t i = 0; i < screens.size(); i++) {             // (before any "children" is taken out below)
            const Screen& s = screens[i];
            if(!s.def.is_object()) continue;
            Built& b = built[i];
            b.own = b.widgets = count_widgets(s.def, kMaxProjectWidgets);
            b.heavy = count_heavy_widgets(s.def);
            b.cells = count_table_cells(s.def);
            std::vector<std::string> seen{ jstr(s.def, "name", "") };
            for(std::string next = jstr(s.def, "template", ""); !next.empty() && seen.size() <= 8;) {
                auto t = by_name.find(next);
                if(t == by_name.end() || std::find(seen.begin(), seen.end(), next) != seen.end() || jbool(t->second->def, "popup", false)) break;
                seen.push_back(next);
                b.widgets += count_widgets(t->second->def, kMaxProjectWidgets);
                b.heavy += count_heavy_widgets(t->second->def);
                b.cells += count_table_cells(t->second->def);
                next = jstr(t->second->def, "template", "");
            }
        }
        size_t widgets = 0;
        for(size_t i = 0; i < screens.size(); i++) {
            Screen& s = screens[i];
            if(!s.def.is_object()) continue;
            const size_t n = built[i].widgets, heavy = built[i].heavy;
            const bool with_template = n != built[i].own;
            const std::string with = with_template ? " with those of its template \"" + jstr(s.def, "template", "") + "\"" : "";
            widgets += n;
            const std::string name = jstr(s.def, "name", "");
            if(n > kMaxScreenWidgets) {
                c.file = s.file;
                c.add(s.file == pj ? "screen \"" + name + "\"" : "", "the screen has more than " + std::to_string(kMaxScreenWidgets) + " widgets" + with + ": it is not built, and its widgets are not checked");
                s.def.erase("children");
            }
            else if(const double ms = static_cast<double>(n - std::min(heavy, n)) * open_cost().widget_ms + static_cast<double>(heavy) * open_cost().heavy_ms
                                      + static_cast<double>(built[i].cells) * open_cost().cell_ms; ms > open_cost().slow_ms) {
                // (said, and the screen is built and checked as ever: it works, it is slow to open)
                c.file = s.file;
                if(built[i].cells)                               // (a table is one widget: its cells are what takes the time)
                    c.add(s.file == pj ? "screen \"" + name + "\"" : "", "the screen has " + std::to_string(n) + " widgets" + with + " and " + std::to_string(built[i].cells)
                          + " cells in its tables: a Raspberry Pi 4 needs about " + vformat("%.1f", ms / 1000) + " s to open it (a cell of a table: about " + vformat("%g", open_cost().cell_ms)
                          + " ms there; a widget: " + vformat("%g", open_cost().widget_ms) + " to " + vformat("%g", open_cost().heavy_ms) + " ms)");
                else c.add(s.file == pj ? "screen \"" + name + "\"" : "", "the screen has " + std::to_string(n) + " widgets" + with + (heavy ? ", " + std::to_string(heavy) + " of them data displays, text fields or meters" : "")
                      + ": a Raspberry Pi 4 needs about " + vformat("%.1f", ms / 1000) + " s to open it (a label, a bar, a button: about " + vformat("%g", open_cost().widget_ms)
                      + " ms each there; a data display, a text field, a meter: about " + vformat("%g", open_cost().heavy_ms) + " ms)");
            }
            if(n <= kMaxScreenWidgets && widgets > kMaxProjectWidgets) {
                c.file = pj;
                c.add("screens", "the project has more than " + std::to_string(kMaxProjectWidgets) + " widgets" + (with_template ? " (those of a template count in every screen that uses it)" : "")
                                 + ": the widgets of \"" + name + "\" and of the screens after it are not checked");
                for(size_t k = i; k < screens.size(); k++) if(screens[k].def.is_object()) screens[k].def.erase("children");
                break;
            }
        }
        c.file = pj;
    }
    c.file = pj;

    // the sections of project.json
    check_scripts(c, root);
    check_alarms(c, root);
    check_section_values(c, root);
    check_recipes(c, root);
    check_screen_saver(c, root);
    check_usability(c, root);
    check_mqtt_tls(c, root);
    check_start_screen(c, root);
    check_locale(c, root);
    check_system_language(c, root);
    check_system_access(c, root, screens);
    check_remote(c, root);
    check_mail(c, root);
    check_uploads(c, root);
    check_scanner(c, root);
    check_transfers(c, root);
    check_sound(c, root);
    check_schedules(c, root);

    // the screens: templates, then every widget
    check_templates(c, screens);
    for(const Screen& s : screens) {
        if(!s.def.is_object()) continue;
        c.file = s.file;
        c.walk(s.def, s.file == pj ? "screen \"" + jstr(s.def, "name", "") + "\"" : "", true);
    }
    check_connectivity(c, root, screens, pj);
    // buttons held down (a jog: ON while pressed) and no heartbeat: if the HMI freezes, or its connection goes, while one
    // is held, the HMI cannot take the ON back - only the PLC can, and it needs a heartbeat to see it (README "Heartbeat")
    c.file = pj;
    if(c.held_buttons) {
        bool plc = false, beat = false;
        if(const json* dl = jget(root, "drivers"); dl && dl->is_array())
            for(const json& d : *dl) {
                if(!d.is_object() || !jbool(d, "enabled", true) || !Driver::heartbeat_type(jstr(d, "type", ""))) continue;
                plc = true;
                if(!jstr(d, "heartbeat_tag", "").empty()) beat = true;
            }
        if(plc && !beat)
            c.advise("drivers", "the screens have buttons that are held down (on_press / on_release) and no PLC driver has a heartbeat: if the HMI freezes "
                                "or its connection goes while one is held, only the PLC can drop the output - give the driver a \"heartbeat_tag\" and let the "
                                "PLC watch it (README: Heartbeat)");
    }
    // a PLC and no "users" (#452): anybody at the device opens the system settings - and there the driver's settings, Deploy,
    // Storage ... Advice: a machine in a locked cabinet, or one where everybody may, needs none
    if(!c.has_users)
        if(const json* dl = jget(root, "drivers"); dl && dl->is_array() && std::any_of(dl->begin(), dl->end(), [](const json& d) {
               return d.is_object() && jbool(d, "enabled", true) && Driver::heartbeat_type(jstr(d, "type", ""));
           })) {
            const ProjectAccess pa = ProjectAccess::of(root);
            c.advise("users", "the project talks to a PLC and has no \"users\": without users anybody who " +
                              (pa.hold == "none" ? std::string("presses a button with { \"action\": \"system\" }")
                                                 : "holds the " + pa.hold + " corner for " + vformat("%g", pa.hold_s) + " s") +
                              " opens the system settings (the driver's settings, Deploy, Storage ...) - add \"users\" where that matters (README: Users)");
        }
    // a numbered driver name of 0.11.0 ("<name>#2", the second driver of one name): drivers are not numbered any more
    // (#483) - an alarm, a binding or a lamp on sys.comm.lost.<name>#2 finds no tag. Advice: name the drivers. (Not when a
    // driver is called "<name>#2": the designer's Save gives an old project's drivers the names 0.11.0 ran them under.)
    {
        const std::vector<std::string> named = driver_names(jget(root, "drivers"));
        auto numbered = [&named](const std::string& t) {
            const std::string pre = kCommLostTagPrefix;
            const size_t hash = t.rfind('#');
            return t.rfind(pre, 0) == 0 && std::find(named.begin(), named.end(), t.substr(pre.size())) == named.end() &&
                   hash != std::string::npos && hash > pre.size() && hash + 1 < t.size() &&
                   std::all_of(t.begin() + static_cast<std::ptrdiff_t>(hash) + 1, t.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) != 0; });
        };
        auto say = [&](const std::string& file, const std::string& where, const std::string& what, const std::string& t) {
            c.file = file;
            c.advise(where, what + ": \"" + t + "\": up to 0.11.0 the second driver of one name was called \"<name>#2\" - drivers are not numbered "
                            "any more: give each driver its own \"name\" and name its tag sys.comm.lost.<that name>");
        };
        for(const SysTagUse& u : c.sys_uses) if(numbered(u.tag)) say(u.file, u.where, u.what, u.tag);
        // (the tag of an alarm: the runtime checks it, not this part - "unknown tag" is said there)
        if(const json* al = jget(root, "alarms")) if(const json* items = jget(*al, "items"); items && items->is_array())
            for(size_t i = 0; i < items->size(); i++)
                if(const std::string t = jstr((*items)[i], "tag", ""); numbered(t))
                    say(pj, "alarms.items[" + std::to_string(i) + "] (" + jstr((*items)[i], "name", "?") + ")", "tag", t);
    }
    if(sys_uses) *sys_uses = std::move(c.sys_uses);
    return c.out;
}

std::vector<CheckProblem> unknown_sys_tags(const std::vector<SysTagUse>& uses, const std::function<bool(const std::string&)>& exists)
{
    std::vector<CheckProblem> out;
    for(const SysTagUse& u : uses) {
        if(exists(u.tag)) continue;
        out.push_back({ u.file, u.where, u.what + ": unknown tag \"" + u.tag + "\" (the runtime has no such sys. tag; or the feature it belongs to is not set up in project.json)" });
    }
    return out;
}

std::vector<CheckProblem> guarded_sys_writes(const std::vector<SysTagUse>& uses, const std::function<bool(const std::string&)>& guarded)
{
    std::vector<CheckProblem> out;
    for(const SysTagUse& u : uses) {
        if(!u.writes || !guarded(u.tag)) continue;
        out.push_back({ u.file, u.where, u.what + ": \"" + u.tag + "\" belongs to a page of the system settings: only a person on that page changes it, "
                                         "a project's screen, action or schedule does not (nothing is written) - open the page with { \"action\": \"system\" }" });
    }
    return out;
}

} // namespace hml
