// `hml_runtime --check` (check.hpp): check_project() reads the files of a project and calls the parts of the check
// in their order. Here too: what the project defines (tags, texts, scripts, groups ...) with its misspelled keys,
// and what every part uses - a tag that exists, an "@id" of the texts, a format, a value a tag can hold, an image.
// (The parts of the check: see check_internal.hpp.)
#include "check_internal.hpp"
#include "sys_tags.hpp"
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

std::set<std::string> str_set(const json& arr)
{
    std::set<std::string> out;
    if(arr.is_array()) for(const json& v : arr) if(v.is_string()) out.insert(v.get<std::string>());
    return out;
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
            // A constant the tag does not take as it is written: outside its min / max the nearest limit is written,
            // a fraction for an int tag is rounded - without a word on the device (review 4).
            const double n = v.is_number() ? v.get<double>() : std::strtod(v.get<std::string>().c_str(), nullptr);
            if(auto r = tag_range.find(tag); r != tag_range.end() && (n < r->second.first || n > r->second.second))
                add(where, what + ": " + v.dump() + " is outside the limits of \"" + tag + "\" (" + number_text(r->second.first) + " .. " + number_text(r->second.second) + "): the nearest limit is written");
            else if(type == "int" && std::isfinite(n) && n != std::floor(n))
                add(where, what + ": " + v.dump() + " has a fraction, \"" + tag + "\" is int: it is rounded");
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
        if(ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".bmp" && ext != ".gif") add(where, what + ": \"" + src + "\" is not a PNG, JPEG, BMP or GIF");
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
                if(t.is_object() && (t.contains("min") || t.contains("max")))
                    c.tag_range[n] = { jnum(t, "min", -1e300), jnum(t, "max", 1e300) };
            }
        }
    }
    // ---- misspelled keys (review 3 MD1 / FR3): "flood_cout", "mni" ... were taken silently by the sections below.
    // (A key that starts with "_" is a note. The keys of the other sections are looked at where those are checked.)
    {
        auto unknown = [&c](const std::string& where, const json& o, const std::set<std::string>& known) {
            if(!o.is_object()) return;
            for(auto k = o.begin(); k != o.end(); ++k)
                if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add(where, "unknown key \"" + k.key() + "\" (ignored by the runtime)");
        };
        // (the sections are one table, with what each means for the fingerprint of a project: access.hpp)
        static const std::set<std::string> top = [] { std::set<std::string> t; for(const SectionInfo& s : project_sections()) t.insert(s.name); return t; }();
        unknown("", root, top);
        if(const json* m = jget(root, "comm_warning_reopen_min"); m && !(m->is_number() && m->get<double>() >= 0))
            c.add("comm_warning_reopen_min", "minutes, 0 or more (after that time the \"No connection\" badge an operator folded opens again; 0 = only when something new goes wrong)");
        static const std::set<std::string> log_db{ "enabled", "path", "retention_days", "max_rows", "max_size_mb", "commit_s" };
        auto with_db = [](std::set<std::string> s) { s.insert(log_db.begin(), log_db.end()); return s; };
        if(const json* s = jget(root, "display")) unknown("display", *s, { "width", "height", "zoom", "rotation", "max_fps", "dpi", "draw_share",
                                                                            "console", "drm", "fbdev", "input", "splash", "splash_bg", "touch" });
        if(const json* s = jget(root, "theme")) unknown("theme", *s, { "dark", "primary", "secondary", "font" });
        if(const json* s = jget(root, "alarms"))
            unknown("alarms", *s, with_db({ "items", "ack_level", "flood_count", "flood_minutes", "shelve_level", "shelve_minutes", "shelve_reasons" }));
        if(const json* s = jget(root, "data_log")) {
            unknown("data_log", *s, with_db({ "groups" }));
            if(const json* gs = jget(*s, "groups"); gs && gs->is_array())
                for(size_t i = 0; i < gs->size(); i++)
                    unknown("data_log.groups[" + std::to_string(i) + "]", (*gs)[i], { "name", "tags", "interval_ms", "trigger", "trigger_tag", "enabled" });
        }
        if(const json* s = jget(root, "operation_log")) unknown("operation_log", *s, with_db({ "user_tag" }));
        // (a log that forgets at once: "max_rows": 1 for the operation log left no trail of who did what)
        for(const char* log : { "alarms", "data_log", "operation_log", "system_log" })
            if(const json* s = jget(root, log); s && s->is_object()) {
                std::string few;
                log_max_rows(*s, 100000, &few);
                if(!few.empty()) c.add(log, few);
            }
        if(const json* s = jget(root, "system_log")) unknown("system_log", *s, with_db({ "level" }));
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
                unknown(where, t, { "name", "type", "init", "min", "max", "comment" });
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
};

static const OpenCost& open_cost()
{
    static const OpenCost cost = [] {
        const json& o = schema()["open_cost"];
        return OpenCost{ o["widget_ms"].get<double>(), o["heavy_ms"].get<double>(), o["slow_ms"].get<double>(), str_set(o["heavy"]) };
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

static double open_ms_on_small_device(const json& screen, size_t widgets)
{
    const size_t heavy = count_heavy_widgets(screen);
    return static_cast<double>(widgets - std::min(heavy, widgets)) * open_cost().widget_ms + static_cast<double>(heavy) * open_cost().heavy_ms;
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
    check_simulation(c, root, from_device);
    check_script_writes(c, root, from_device);

    // the screens are read first (their names are needed for goto / popup), and looked at last
    std::vector<Screen> screens;
    read_screens(c, root, pj, screens, screen_names);
    // (a screen, a project with more widgets than anybody draws: said, and its widgets are not looked at by any part
    // below - half a million of them took more than a minute)
    {
        size_t widgets = 0;
        for(size_t i = 0; i < screens.size(); i++) {
            Screen& s = screens[i];
            if(!s.def.is_object()) continue;
            const size_t n = count_widgets(s.def, kMaxProjectWidgets);
            widgets += n;
            const std::string name = jstr(s.def, "name", "");
            if(n > kMaxScreenWidgets) {
                c.file = s.file;
                c.add(s.file == pj ? "screen \"" + name + "\"" : "", "the screen has more than " + std::to_string(kMaxScreenWidgets) + " widgets: it is not built, and its widgets are not checked");
                s.def.erase("children");
            }
            else if(const double ms = open_ms_on_small_device(s.def, n); ms > open_cost().slow_ms) {
                // (said, and the screen is built and checked as ever: it works, it is slow to open)
                c.file = s.file;
                const size_t heavy = count_heavy_widgets(s.def);
                c.add(s.file == pj ? "screen \"" + name + "\"" : "", "the screen has " + std::to_string(n) + " widgets" + (heavy ? ", " + std::to_string(heavy) + " of them data displays, text fields or meters" : "")
                      + ": a Raspberry Pi 4 needs about " + vformat("%.1f", ms / 1000) + " s to open it (a label, a bar, a button: about " + vformat("%g", open_cost().widget_ms)
                      + " ms each there; a data display, a text field, a meter: about " + vformat("%g", open_cost().heavy_ms) + " ms)");
            }
            if(n <= kMaxScreenWidgets && widgets > kMaxProjectWidgets) {
                c.file = pj;
                c.add("screens", "the project has more than " + std::to_string(kMaxProjectWidgets) + " widgets: the widgets of \"" + name + "\" and of the screens after it are not checked");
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
    check_recipes(c, root);
    check_screen_saver(c, root);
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
