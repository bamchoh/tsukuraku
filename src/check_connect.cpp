// `hml_runtime --check`, how the parts of a project are connected (issue #491, stage 1). Four pieces of advice - never
// problems: the project runs as it is written:
//   1. a button that does nothing when it is pressed
//   2. a tag that is shown, or used by an alarm, and that nothing gives a value
//   3. a tag that is written and used nowhere
//   4. a screen that nothing opens
// It gathers what each screen shows for the equipment of the project ("equipment", stage 3: check_equipment.cpp).
// "equipment" itself is no use of a tag or a screen: advice 2 - 4 are the same with it and without it.
// The designer's problem list says the same in the same words (tools/designer/renderer/js/model_connect.js).
// A script cannot be read: a tag or a screen named anywhere in the code of a script counts as used and as written (no
// advice that may be wrong; a miss is better). A place that is not known counts the same way.
// (The parts of the check: see check_internal.hpp.)
#include <fstream>
#include <sstream>
#include "check_internal.hpp"
#include "json_safe.hpp"

namespace hml {
inline namespace check_detail {

namespace {

enum : int { GET = 1, PUT = 2, USE = 4, NEED = 8 };      // GET: something gives it a value. PUT: an action or a widget writes it.
                                                         // USE: shown, alarmed, mapped, logged, transferred, published ...  NEED: shown or alarmed
struct Conn {
    const Checker& c;
    std::map<std::string, int> role;                      // a tag of the project -> what is known of it
    std::string code;                                     // the text of every script
    std::set<std::string> refs;                           // every text that may name a screen
    bool script_unknown = false;
    std::set<std::string>* shown = nullptr;               // while a screen is walked: the tags its widgets show (NEED)
    explicit Conn(const Checker& ck) : c(ck) {}
    void mark(const std::string& t, int f)
    {
        if(!c.tags.count(t)) return;
        role[t] |= f;
        if(shown && (f & NEED)) shown->insert(t);
    }
    void mark(const json& v, int f) { if(v.is_string()) mark(v.get_ref<const std::string&>(), f); }
};

std::string lower(std::string s) { for(char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); return s; }

// does the value hold an action: { "action": "..." }, or a list with one
bool has_action(const json* v)
{
    if(!v) return false;
    if(v->is_object()) { const json* a = jget(*v, "action"); return a && a->is_string() && !a->get_ref<const std::string&>().empty(); }
    if(v->is_array()) return std::any_of(v->begin(), v->end(), [](const json& x) { return has_action(&x); });
    return false;
}

// every text of an action list (or of anything else): what the actions write is PUT, the rest is only known to be there
void generic(Conn& k, const json& j, int f, bool keys)
{
    if(j.is_string()) { k.mark(j, f); return; }
    if(j.is_array()) { for(const json& x : j) generic(k, x, f, keys); return; }
    if(!j.is_object()) return;
    if(const json* a = jget(j, "action"); a && a->is_string()) {
        const std::string name = lower(a->get<std::string>());
        if(name == "set" || name == "toggle" || name == "inc" || name == "dec") { k.mark(j.value("tag", json("")), PUT | GET); return; }
        if(name == "popup") {
            if(const json* set = jget(j, "set"); set && set->is_object()) for(auto it = set->begin(); it != set->end(); ++it) k.mark(it.key(), PUT | GET);
            return;
        }
        if(name != "script" && name != "call") return;                // (goto, close ... name no tag)
    }
    for(auto it = j.begin(); it != j.end(); ++it) {
        if(it.key() == "code" || it.key() == "name" || it.key() == "title") continue;
        if(keys) k.mark(it.key(), f);
        generic(k, it.value(), f, keys);
    }
}

// the tags a binding or an animation reads: { "tag": "x" } and the conditions { "gt": { "tag": "y" } } (strings that are not a tag key are left alone)
void shown_any(Conn& k, const json& j, bool strings)
{
    if(j.is_string()) { if(strings) k.mark(j, USE | NEED); return; }
    if(j.is_array()) { for(const json& x : j) shown_any(k, x, strings); return; }
    if(!j.is_object()) return;
    for(auto it = j.begin(); it != j.end(); ++it) {
        const std::string& key = it.key();
        if(it.value().is_string()) { if(key == "tag" || key == "x_tag" || key == "y_tag" || key == "when") k.mark(it.value(), USE | NEED); }
        else shown_any(k, it.value(), false);
    }
}

void bind_roles(Conn& k, const json& w, const json& b)
{
    if(b.is_string()) { k.mark(b, USE | NEED | (bind_writes(w, "", b) ? PUT | GET : 0)); return; }
    if(!b.is_object()) return;
    for(auto it = b.begin(); it != b.end(); ++it) {
        const json& spec = it.value();
        const int put = bind_writes(w, it.key(), spec) ? PUT | GET : 0;
        if(spec.is_string()) { k.mark(spec, USE | NEED | put); continue; }
        if(!spec.is_object()) continue;
        for(auto s = spec.begin(); s != spec.end(); ++s) {
            if(s.key() == "tag") k.mark(s.value(), USE | NEED | put);
            else if(s.value().is_object()) shown_any(k, s.value(), false);
        }
    }
}

std::string who(const json& w)
{
    std::string n = jstr(w, "name", "");
    if(n.empty()) n = jstr(w, "text", "");
    return n.empty() ? std::string() : " \"" + n + "\"";
}

struct Walk {
    Conn& k;
    Checker& c;
    void widget(const json& w, const std::string& path, bool emit, bool screen)
    {
        if(!w.is_object()) return;
        const std::string type = screen ? "" : jstr(w, "type", "");
        bool press = false, acts = false;
        static const std::set<std::string> presses{ "on_click", "on_press", "on_release", "on_long_press", "on_long_press_repeat" };
        for(auto it = w.begin(); it != w.end(); ++it) {
            const std::string& key = it.key();
            const json& v = it.value();
            if(key == "children") {
                if(!v.is_array()) continue;
                for(size_t i = 0; i < v.size(); i++) widget(v[i], (path.empty() ? std::string() : path + ".") + "children[" + std::to_string(i) + "]", emit, false);
            }
            else if(key.rfind("on_", 0) == 0) {
                generic(k, v, GET | USE, false);
                if(presses.count(key)) press = true;
                if(has_action(&v)) acts = true;
            }
            else if(key == "bind") bind_roles(k, w, v);
            else if(key == "animate") shown_any(k, v, false);
            else if(key == "tag" || key == "x_tag" || key == "y_tag") k.mark(v, USE | NEED);
            else if(key == "tags" || key == "series" || key == "held_feedback") shown_any(k, v, true);
            else if(key == "rows" || key == "columns" || key == "cells") shown_any(k, v, false);
            else if(key == "filter_tag" || key == "clear_tag") k.mark(v, GET | USE);
        }
        if(!emit || screen || type.empty()) return;
        if(acts) return;
        if(type == "button") { if(jbool(w, "checkable", false) && w.contains("bind")) return; }      // (a checked, bound button writes its tag)
        else if(!press || w.contains("bind")) return;
        const std::string what = type == "button" ? "give it an action (on_click), or make it a label" : "give it an action, or take its empty on_click out";
        c.advise(path + " (" + type + ")", type + who(w) + ": pressing it does nothing - " + what);
    }
};

void collect_code(Conn& k, const json& j)
{
    if(j.is_array()) { for(const json& x : j) collect_code(k, x); return; }
    if(!j.is_object()) return;
    for(auto it = j.begin(); it != j.end(); ++it) {
        if(it.key() == "code") {
            if(it.value().is_string()) k.code += it.value().get_ref<const std::string&>() + "\n";
            else if(it.value().is_array()) for(const json& l : it.value()) if(l.is_string()) k.code += l.get_ref<const std::string&>() + "\n";
        }
        else collect_code(k, it.value());
    }
}

void collect_refs(Conn& k, const json& j)
{
    if(j.is_string()) { k.refs.insert(j.get<std::string>()); return; }
    if(j.is_array()) { for(const json& x : j) collect_refs(k, x); return; }
    if(!j.is_object()) return;
    for(auto it = j.begin(); it != j.end(); ++it) if(it.key() != "name" && it.key() != "text" && it.key() != "title") collect_refs(k, it.value());
}

// A name a script builds: tag["m" .. i .. "_state"], goto_screen("page" .. n). Every text in quotes of the expression
// goes to `pieces`; an expression with no text in quotes (tag[name]) makes `any` true: then any name may be meant.
// A plain tag["x"] / goto_screen("x") is left alone - the name itself is in the code.
void built_names(const std::string& code, const std::string& open, char close, std::set<std::string>& pieces, bool& any)
{
    for(size_t a = code.find(open); a != std::string::npos; a = code.find(open, a + 1)) {
        if(a > 0) { const char p = code[a - 1]; if(std::isalnum(static_cast<unsigned char>(p)) || p == '_' || p == '.' || p == ':') continue; }
        size_t i = a + open.size();
        int depth = 0;
        std::string expr;
        for(; i < code.size(); i++) {
            const char ch = code[i];
            if(ch == '"' || ch == '\'') {                                  // a text in quotes, as it is
                const size_t e = code.find(ch, i + 1);
                if(e == std::string::npos) break;
                expr += code.substr(i, e - i + 1);
                i = e;
                continue;
            }
            if(ch == '(' || ch == '[') depth++;
            else if(ch == ')' || ch == ']') { if(depth == 0) break; depth--; }
            else if(ch == '\n' || (ch == ',' && close == ')' && depth == 0)) break;
            expr += ch;
        }
        size_t b = expr.find_first_not_of(" \t");
        size_t e = expr.find_last_not_of(" \t");
        if(b == std::string::npos) continue;
        expr = expr.substr(b, e - b + 1);
        const char q = expr[0];
        if((q == '"' || q == '\'') && expr.size() >= 2 && expr.back() == q && expr.find(q, 1) == expr.size() - 1) continue;   // one text
        bool found = false;
        for(size_t s = 0; s < expr.size(); s++) {
            if(expr[s] != '"' && expr[s] != '\'') continue;
            const size_t t = expr.find(expr[s], s + 1);
            if(t == std::string::npos) break;
            if(t > s + 1) { pieces.insert(expr.substr(s + 1, t - s - 1)); found = true; }
            s = t;
        }
        if(!found) any = true;
    }
}

bool has_piece(const std::string& name, const std::set<std::string>& pieces)
{
    return std::any_of(pieces.begin(), pieces.end(), [&](const std::string& p) { return name.find(p) != std::string::npos; });
}

// a tag with a starting value that is not nothing (0, "", false): a fixed value, such as a set point or a limit
bool fixed_value(const json& tag)
{
    const json* init = tag.is_object() ? jget(tag, "init") : nullptr;
    if(!init) return false;
    if(init->is_string()) return !init->get_ref<const std::string&>().empty();
    if(init->is_number()) return init->get<double>() != 0;
    if(init->is_boolean()) return init->get<bool>();
    return !init->is_null();
}

// "${name}" of a template: the text the instance gives
void substitute(json& j, const std::map<std::string, std::string>& args)
{
    if(j.is_string()) {
        std::string t = j.get<std::string>();
        for(size_t a = t.find("${"); a != std::string::npos;) {
            const size_t b = t.find('}', a + 2);
            if(b == std::string::npos) break;
            auto it = args.find(t.substr(a + 2, b - a - 2));
            if(it == args.end()) { a = t.find("${", a + 2); continue; }
            t.replace(a, b - a + 1, it->second);
            a = t.find("${", a + it->second.size());
        }
        j = t;
    }
    else if(j.is_structured()) for(auto& x : j) substitute(x, args);
}


} // namespace

void check_connectivity(Checker& c, const json& root, const std::vector<Screen>& screens, const std::string& pj)
{
    Conn k(c);
    const fs::path dir = c.dir;
    collect_code(k, root);
    for(const Screen& s : screens) collect_code(k, s.def);
    if(const json* sl = jget(root, "scripts"); sl && sl->is_array())
        for(const json& s : *sl) {
            const std::string f = s.is_object() ? jstr(s, "file", "") : "";
            if(f.empty() || !Checker::inside(f)) continue;
            std::ifstream in(dir / fs::u8path(f), std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            k.code += text.str() + "\n";
        }

    // ---- the sections of project.json
    for(auto it = root.begin(); it != root.end(); ++it) {
        const std::string& key = it.key();
        const json& v = it.value();
        if(key == "tags" || key == "texts" || key == "languages" || key == "screens" || key == "equipment" || key.empty() || key[0] == '_') continue;
        collect_refs(k, v);
        if(key == "drivers" && v.is_array()) {
            for(const json& d : v) {
                if(!d.is_object()) continue;
                for(auto di = d.begin(); di != d.end(); ++di) {
                    if(di.key() == "publish") { generic(k, di.value(), USE, false); continue; }
                    if(di.key() == "map" && di.value().is_array()) {
                        for(const json& row : di.value()) generic(k, row, lower(jstr(row, "access", "")) == "wo" ? USE : GET | USE, false);
                        continue;
                    }
                    generic(k, di.value(), GET | USE, false);
                }
            }
        }
        else if(key == "simulation" && v.is_object()) {
            if(const json* items = jget(v, "items"); items && items->is_array())
                for(const json& row : *items) {
                    if(!row.is_object()) continue;
                    k.mark(row.value("tag", json("")), GET | USE);
                    k.mark(row.value("target", json("")), USE);
                    k.mark(row.value("when", json("")), USE);
                }
        }
        else if(key == "alarms" && v.is_object()) {
            if(const json* items = jget(v, "items"); items && items->is_array())
                for(const json& a : *items) {
                    if(!a.is_object()) continue;
                    k.mark(a.value("tag", json("")), USE | NEED);
                    k.mark(a.value("value_tag", json("")), USE | NEED);
                    for(auto ai = a.begin(); ai != a.end(); ++ai) if(ai.value().is_structured()) generic(k, ai.value(), GET | USE, false);
                }
            for(auto ai = v.begin(); ai != v.end(); ++ai) if(ai.key() != "items" && ai.value().is_structured()) generic(k, ai.value(), GET | USE, false);
        }
        else if(key == "transfers" && v.is_array()) {
            for(const json& t : v) {
                if(!t.is_object()) continue;
                k.mark(t.value("from", json("")), USE);
                k.mark(t.value("to", json("")), GET | USE);
            }
        }
        else generic(k, v, GET | USE, true);
    }
    // a data log group without "tags" records every tag
    bool log_all = false;
    for(const auto& g : c.groups) { if(g.second.empty()) log_all = true; for(const std::string& t : g.second) k.mark(t, USE); }

    // ---- the screens: their widgets, and what a template builds into them
    std::map<std::string, const Screen*> by_name;
    for(const Screen& s : screens) if(s.def.is_object()) by_name.emplace(jstr(s.def, "name", ""), &s);
    Walk walk{ k, c };
    std::map<std::string, std::set<std::string>> shown_on;   // screen -> the tags its widgets (and its template's) show
    for(const Screen& s : screens) {
        if(!s.def.is_object()) continue;
        const std::string name = jstr(s.def, "name", "");
        k.shown = &shown_on[name];
        c.file = s.file;
        const std::string path = s.file == pj ? "screen \"" + name + "\"" : "";
        walk.widget(s.def, path, true, true);
        collect_refs(k, s.def);
        // the widgets of the template, as this screen builds them
        const json* args = jget(s.def, "template_args");
        std::map<std::string, std::string> map{ { "screen", name } };
        if(args && args->is_object())
            for(auto a = args->begin(); a != args->end(); ++a)
                map[a.key()] = a.value().is_string() ? a.value().get<std::string>() : a.value().is_boolean() ? (a.value().get<bool>() ? "true" : "false") : json_text(a.value());
        std::set<std::string> seen{ name };
        for(std::string next = jstr(s.def, "template", ""); !next.empty() && seen.size() <= 8;) {
            auto t = by_name.find(next);
            if(t == by_name.end() || !seen.insert(next).second || jbool(t->second->def, "popup", false)) break;
            if(const json* ch = jget(t->second->def, "children"); ch && ch->is_array()) {
                json copy = json::object();
                copy["children"] = *ch;
                substitute(copy, map);
                walk.widget(copy, "", false, true);
            }
            next = jstr(t->second->def, "template", "");
        }
        k.shown = nullptr;
    }
    c.file = pj;

    // ---- the names a script builds
    std::set<std::string> tag_pieces, screen_pieces;
    bool any_tag = false, any_screen = false;
    built_names(k.code, "tag[", ']', tag_pieces, any_tag);
    built_names(k.code, "goto_screen(", ')', screen_pieces, any_screen);
    std::set<std::string> fixed;
    if(const json* tl = jget(root, "tags"); tl && tl->is_array())
        for(const json& t : *tl) if(fixed_value(t)) fixed.insert(jstr(t, "name", ""));

    // ---- the tags
    for(const std::string& t : c.tags) {
        if(any_tag) break;                                // a script may give and use any tag (tag[name])
        int r = k.role.count(t) ? k.role[t] : 0;
        if(!k.code.empty() && k.code.find(t) != std::string::npos) r |= GET | PUT | USE;
        if(has_piece(t, tag_pieces)) r |= GET | PUT | USE;
        if(fixed.count(t)) r |= GET;
        if(log_all) r |= USE;
        if((r & NEED) && !(r & (GET | PUT)))
            c.advise("tags", "tag \"" + t + "\": it is shown (or used by an alarm), but nothing gives it a value - map it to a PLC address, add it to \"simulation\", "
                             "or write it from an action, a script or a transfer");
        else if((r & PUT) && !(r & (USE | NEED)))
            c.advise("tags", "tag \"" + t + "\": it is written, but nothing uses it - show it, use it in an alarm or a data log, map it to a PLC address, "
                             "or delete it");
    }

    // ---- the screens that nothing opens
    std::string start = jstr(root, "start_screen", "");
    for(const Screen& s : screens) if(start.empty() && s.def.is_object()) { start = jstr(s.def, "name", ""); break; }
    for(const Screen& s : screens) {
        if(any_screen) break;                             // a script may open any screen (goto_screen(name))
        if(!s.def.is_object()) continue;
        const std::string name = jstr(s.def, "name", "");
        if(has_piece(name, screen_pieces)) continue;
        if(name.empty() || name == start || name.rfind("__", 0) == 0 || k.refs.count(name) || (!k.code.empty() && k.code.find(name) != std::string::npos)) continue;
        c.file = s.file;
        c.advise(s.file == pj ? "screen \"" + name + "\"" : "", "screen \"" + name + "\": nothing opens it - make it the start screen, or open it with a goto or popup action "
                                                              "(or from a script), or delete it");
    }
    c.file = pj;

    // ---- the equipment
    auto shown_by_code = [&](const std::string& t) { return any_tag || has_piece(t, tag_pieces) || (!k.code.empty() && k.code.find(t) != std::string::npos); };
    if(const json* eq = jget(root, "equipment")) {
        std::set<std::string> watched;                                 // the tags the alarms watch
        if(const json* al = jget(root, "alarms"); al && al->is_object())
            if(const json* items = jget(*al, "items"); items && items->is_array())
                for(const json& a : *items) if(a.is_object()) watched.insert(jstr(a, "tag", ""));
        check_equipment(c, *eq, watched, shown_on, shown_by_code);
    }
}

} // namespace check_detail
} // namespace hml
