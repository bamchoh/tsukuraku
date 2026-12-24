// `hml_runtime --check`, the screens: every widget against what the designer knows (check_schema.inc: types, keys,
// style properties, binds, actions, animations) and against the project (tags, screens, texts, images, groups);
// reading the screen files with their names and popups; templates.
// (The parts of the check: see check_internal.hpp.)
#include <cctype>
#include <functional>
#include <optional>
#include "alarm_view.hpp"
#include "check_internal.hpp"
#include "driver.hpp"
#include "system_settings.hpp"
#include "ui.hpp"

namespace hml {
inline namespace check_detail {

// ================================================================ a widget

void Checker::check_style(const std::string& where, const std::string& sel, const json& st)
{
    static const std::set<std::string> known = str_set(schema()["style"]);
    if(!st.is_object()) { add(where, sel + " is not an object"); return; }
    for(auto it = st.begin(); it != st.end(); ++it) {
        if(!known.count(it.key())) add(where, sel + ": unknown style property \"" + it.key() + "\"");
        else if(it.key() == "bg_image" && it.value().is_string()) need_image(where, sel + ".bg_image", it.value().get<std::string>());
    }
}

// Does the widget write the tag of this binding ("" = "bind": "tag")? As the runtime decides it (ui_binding.cpp: parse_bindings).
bool bind_writes(const json& w, const std::string& kind, const json& spec)
{
    if(spec.is_object()) if(const json* tw = jget(spec, "two_way"); tw && tw->is_boolean()) return tw->get<bool>();
    const std::string type = jstr(w, "type", "");
    const bool display = type == "numeric_display" || type == "text_display" || type == "password_display";
    const bool entered = type == "textarea" || (display && jbool(w, "input", type == "password_display"));
    const bool turned = type == "slider" || type == "arc" || type == "dropdown" || type == "roller" || type == "datetime_input";
    const bool pressed = type == "switch" || type == "checkbox" || (type == "button" && jbool(w, "checkable", false));
    if(kind.empty()) return entered || turned || pressed;
    if(kind == "text") return entered;
    if(kind == "value") return entered || turned;
    return (kind == "checked" || kind == "on") && pressed;
}

void Checker::check_bind(const std::string& where, const json& b, const json& widget)
{
    static const std::set<std::string> kinds = str_set(schema()["bind"]);
    static const std::set<std::string> conds = str_set(schema()["conditions"]);
    static const std::set<std::string>& spec_keys = known_keys("bind");
    if(b.is_string()) { need_tag(where, "bind", b, bind_writes(widget, "", b)); return; }
    if(!b.is_object()) { add(where, "bind is neither a tag name nor an object"); return; }
    for(auto it = b.begin(); it != b.end(); ++it) {
        const std::string what = "bind." + it.key();
        if(!kinds.count(it.key())) { add(where, "unknown bind \"" + it.key() + "\""); continue; }
        // fill / stroke colour a vector shape: anywhere else the runtime takes them and draws nothing
        const std::string type = jstr(widget, "type", "panel");
        if(it.key() == "fill" && type != "shape")
            add(where, what + " does nothing on a " + type + ": it colours the inside of a \"shape\" ("
                       + (type == "line" ? "a line's colour: bind.stroke)" : "a widget's background: bind.bg_color)"));
        if(it.key() == "stroke" && type != "shape" && type != "line")
            add(where, what + " does nothing on a " + type + ": it colours the outline of a \"shape\" or a \"line\" (a widget's border: bind.border_color)");
        const json& spec = it.value();
        const bool writes = bind_writes(widget, it.key(), spec);
        if(spec.is_string()) { need_tag(where, what, spec, writes); continue; }
        if(!spec.is_object()) { add(where, what + " is neither a tag name nor an object"); continue; }
        if(!spec.contains("tag")) add(where, what + ": no tag");
        int nconds = 0;
        for(auto k = spec.begin(); k != spec.end(); ++k) if(conds.count(k.key())) nconds++;
        if(nconds > 1) add(where, what + ": one condition only (" + std::to_string(nconds) + " given: only the first is used); for a range make a bool tag in a script");
        check_format(where, what + ".format", jget(spec, "format"));
        // A colour by the value of a number or a text tag - a state: 0 stopped, 1 running, 2 fault - and no "default":
        // for a value that is not in the map (7, after a change of the PLC program) the widget has its own colour,
        // which may be the colour of a state. (A bool has two values; the widget's own colour is its other one.)
        if(it.key() == "bg_color" || it.key() == "text_color" || it.key() == "border_color" || it.key() == "image_recolor" || it.key() == "fill" || it.key() == "stroke") {
            const json* map = jget(spec, "map");
            const json* tg = jget(spec, "tag");
            const auto ty = tg && tg->is_string() ? tag_types.find(tg->get<std::string>()) : tag_types.end();
            if(map && map->is_object() && !map->empty() && !map->contains("default") && ty != tag_types.end() && ty->second != "bool")
                add(where, what + ": the map has no \"default\": for a value of \"" + ty->first + "\" that is not in it the widget shows its own colour - give \"default\" the colour of \"unknown\"");
        }
        for(auto k = spec.begin(); k != spec.end(); ++k) {
            if(k.key() == "tag") need_tag(where, what, k.value(), writes);
            else if(conds.count(k.key())) { if(k.value().is_object()) need_tag(where, what + "." + k.key(), k.value().value("tag", json(""))); }
            else if(!spec_keys.count(k.key())) add(where, what + ": unknown key \"" + k.key() + "\"");
        }
    }
}

void Checker::check_actions(const std::string& where, const std::string& ev, const json& acts)
{
    static const std::set<std::string> anims = str_set(schema()["anims"]);
    const json& known = schema()["actions"];
    // A tag set twice in one list reaches the device once, with the last value: the writes of a list go out in the order
    // they are made, a tag written again with its newest value at the place of that write (tag.hpp: dispatch) - "set 1,
    // set 0" is no pulse, and the PLC would not see an ON of a few milliseconds anyway (issue #452 P8).
    std::map<std::string, int> sets;
    for(const json& a : acts.is_array() ? acts : json::array({ acts })) {
        if(!a.is_object()) continue;
        std::string name = jstr(a, "action", "");
        for(char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const std::string tag = jstr(a, "tag", "");
        if((name == "set" || name == "toggle") && !tag.empty() && ++sets[tag] == 2)
            advise(where, ev + ": \"" + tag + "\" is set twice in one action list: only the last value is written to the device, at the place of "
                       "that last write (\"set 1\" then \"set 0\" is no pulse) - for a pulse let the PLC program clear the bit, or write 1 in "
                       "on_press and 0 in on_release");
    }
    for(const json& a : acts.is_array() ? acts : json::array({ acts })) {
        if(!a.is_object()) { add(where, ev + ": an action is an object { \"action\": ... }"); continue; }
        // (in small letters, as the runtime compares it: "Script" runs a script - ui_action.cpp)
        std::string name = jstr(a, "action", "");
        for(char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if(!known.contains(name)) { add(where, ev + ": unknown action \"" + name + "\""); continue; }
        const std::string what = ev + " (" + name + ")";
        std::set<std::string> keys = str_set(known[name]);
        keys.insert("action");
        for(auto k = a.begin(); k != a.end(); ++k) if(!keys.count(k.key())) add(where, what + ": unknown key \"" + k.key() + "\"");
        if(name == "set" || name == "toggle" || name == "inc" || name == "dec") need_tag(where, what, a.value("tag", json("")), true);
        // (inc / dec / toggle count from what the device holds now: it is read first - #531)
        if(name == "toggle" || name == "inc" || name == "dec")
            if(auto no = no_rmw_tags.find(jstr(a, "tag", "")); no != no_rmw_tags.end())
                add(where, what + ": \"" + no->first + "\": " + no->second + " - " + name + " counts from the value the device holds, read first, "
                           "so it is refused (\"Not sent\"); write the value with \"set\", or read the tag (\"rw\")");
        if(name == "set" && a.contains("value")) check_value_for(where, what + ": value", jstr(a, "tag", ""), a["value"]);
        if(name == "call") {
            static const std::set<std::string> fns{ "alarm.ack", "alarm.ack_all", "alarm.shelve", "alarm.procedure", "alarm.export_summary", "alarm_log.export", "data_log.export", "data_log.sample",
                "lang.set", "mail.send", "mail.test", "operation_log.export", "recipe.delete", "recipe.export", "recipe.import", "recipe.save", "recipe.select",
                "recipe.write", "sound.play", "sound.silence", "sound.stop", "system.apply", "system.do", "system.refresh", "system_log.export", "upload.run",
                "user.cancel", "user.key", "user.login", "user.logout", "user.select" };
            // the runtime's own: the keys of the login screen (refused from a project) and the plumbing of the system
            // settings screens; and three that an action does (#452: the runtime still takes them)
            static const std::set<std::string> internal{ "user.key", "user.select", "user.cancel", "system.refresh", "system.leave" };
            static const std::map<std::string, std::string> as_action{ { "lang.set", "{ \"action\": \"language\", \"lang\": ... }" },
                                                                       { "user.login", "{ \"action\": \"login\" }" }, { "user.logout", "{ \"action\": \"logout\" }" } };
            const std::string fn = jstr(a, "fn", "");
            if(internal.count(fn)) add(where, what + ": " + fn + " is an internal function: a project cannot use it");
            else if(auto act = as_action.find(fn); act != as_action.end()) advise(where, what + ": " + fn + " is the same as the action " + act->second + ": use the action");
            else if(!fns.count(fn)) add(where, what + ": unknown fn \"" + fn + "\" (nothing happens)");
            else if(fn == "data_log.sample" || fn == "data_log.export") {
                std::string g = jstr(a, "arg", "");
                if(fn == "data_log.export") g = g.substr(0, g.find(','));
                if(!groups.count(g)) add(where, what + ": " + fn + ": unknown data log group \"" + g + "\"");
            }
        }
        if(name == "goto" || name == "popup" || (name == "close" && a.contains("screen"))) {
            const std::string s = jstr(a, "screen", "");
            if(s.empty()) { if(name != "close") add(where, what + ": no screen"); }
            else if(!screens.count(s) && !(name == "goto" && system_screen(s))) add(where, what + ": unknown screen \"" + s + "\"");
            else if(name == "popup" && !popups.count(s)) add(where, what + ": screen \"" + s + "\" is not a popup (\"popup\": true)");
            else if(name == "close" && screens.count(s) && !popups.count(s)) add(where, what + ": \"" + s + "\" is a screen, not a popup (close closes popups)");
        }
        if(name == "popup") if(const json* set = jget(a, "set"); set && set->is_object())
            for(auto k = set->begin(); k != set->end(); ++k) {
                if(!tag_ok(k.key(), where, what + ": set", true)) add(where, what + ": set: unknown tag \"" + k.key() + "\"");
                else check_value_for(where, what + ": set." + k.key(), k.key(), k.value());
            }
        if(const json* an = jget(a, "anim"); an && an->is_string() && !an->get<std::string>().empty() && !anims.count(an->get<std::string>()))
            add(where, what + ": unknown anim \"" + an->get<std::string>() + "\"");
        if(name == "script") {
            const std::string s = jstr(a, "name", "");
            if(s.empty() && !a.contains("code")) add(where, what + ": neither \"name\" nor \"code\"");
            else if(!s.empty() && !scripts.count(s)) add(where, what + ": unknown script \"" + s + "\"");
        }
        if(name == "language") {
            const std::string l = jstr(a, "lang", "");
            if(!l.empty() && l != "next" && !languages.count(l)) add(where, what + ": \"" + l + "\" is not a language of the project");
        }
    }
}

void Checker::check_animate(const std::string& where, const std::string& type, const json& list)
{
    const json& A = schema()["animate"];
    static const std::set<std::string> keys = str_set(A["keys"]), props = str_set(A["props"]), presets = str_set(A["presets"]), paths = str_set(A["paths"]);
    for(json a : list.is_array() ? list : json::array({ list })) {
        if(a.is_string()) a = json{ { "preset", a } };
        if(!a.is_object()) { add(where, "animate: an animation is an object { \"prop\": ... }"); continue; }
        for(auto k = a.begin(); k != a.end(); ++k) if(!keys.count(k.key())) add(where, "animate: unknown key \"" + k.key() + "\"");
        const std::string preset = jstr(a, "preset", "");
        if(a.contains("preset") && !presets.count(preset)) { add(where, "animate: unknown preset \"" + preset + "\""); continue; }
        const std::string prop = jstr(a, "prop", preset == "spin" ? "rotation" : preset.empty() ? "" : "opa");
        if(prop.empty()) { add(where, "animate: no \"prop\" (or \"preset\")"); continue; }
        if(!props.count(prop)) { add(where, "animate: unknown prop \"" + prop + "\""); continue; }
        if(preset.empty() && prop != "frames" && !a.contains("to")) add(where, "animate: \"" + prop + "\" needs \"to\"");
        if(prop == "frames") {
            if(type != "image") add(where, "animate: \"frames\" is for image widgets");
            const json* fl = jget(a, "files");
            if(!fl || !fl->is_array() || fl->size() < 2) add(where, "animate: \"frames\" needs \"files\" with two pictures or more");
            else for(const json& f : *fl) if(f.is_string()) need_image(where, "animate.files", f.get<std::string>());
        }
        if(const json* p = jget(a, "path"); p && p->is_string() && !paths.count(p->get<std::string>())) add(where, "animate: unknown path \"" + p->get<std::string>() + "\"");
        const bool flash = prop == "opa" || prop == "bg_color" || prop == "text_color";
        const double time = jnum(a, "time", preset == "blink" ? 500 : preset == "pulse" ? 700 : 1000);
        const bool playback = jbool(a, "playback", preset == "blink" || preset == "pulse");
        if(flash && time < (playback ? 167 : 334))
            add(where, "animate: " + std::to_string(static_cast<int>(time)) + " ms flashes faster than 3 times a second (the runtime slows it down)");
        if(const json* wh = jget(a, "when")) {
            if(wh->is_string()) need_tag(where, "animate.when", *wh);
            else if(wh->is_object()) {
                need_tag(where, "animate.when", wh->value("tag", json("")));
                static const std::set<std::string> conds = str_set(schema()["conditions"]);
                for(auto k = wh->begin(); k != wh->end(); ++k) {
                    if(k.key() == "tag" || k.key() == "invert") continue;
                    if(!conds.count(k.key())) add(where, "animate.when: unknown key \"" + k.key() + "\"");
                    else if(k.value().is_object()) need_tag(where, "animate.when." + k.key(), k.value().value("tag", json("")));
                }
            }
            else add(where, "animate.when is neither a tag name nor a condition");
        }
    }
}

// A panel with "overflow": N draws its children up to N px around itself and lets them be pressed there; beyond it they
// are cut (ui_widget.cpp). It does not scroll: "scrollable": true with it is a problem (the runtime turns scrolling off).
// A child placed by x / y that reaches beyond N - by its place and size, or where an animation of its x / y takes it - is
// advice. Measured as LVGL places it: from the panel's edge + border_width + pad (the pad the style does not state: 14,
// as the designer draws it; the theme's is 13 .. 20 by the display). Children in a flex row, aligned, or of a size
// that is no number (a "%", "content") are not measured.
void Checker::check_overflow(const std::string& where, const std::string& path, const json& panel)
{
    const double n = jnum(panel, "overflow", 0);
    if(n == 0 || std::isnan(n)) return;
    if(jhas(panel, "scrollable") && jbool(panel, "scrollable", false))
        add(where, "overflow and \"scrollable\": true: a panel that shows its children outside it does not scroll - leave out one of them");
    const json* ch = jget(panel, "children");
    if(!ch || !ch->is_array() || jhas(panel, "flex")) return;
    const double N = std::clamp(std::trunc(n), 1.0, 1024.0);
    auto number = [](const json& o, const char* k) -> std::optional<double> {
        const json* v = jget(o, k);
        return v && v->is_number() ? std::optional<double>(v->get<double>()) : std::nullopt;
    };
    const json no_style = json::object();
    const json* st = jget(panel, "style");
    const json& s = st && st->is_object() ? *st : no_style;
    const double pad = jnum(s, "pad", 14), border = jnum(s, "border_width", 0);
    const double left = border + jnum(s, "pad_left", pad), top = border + jnum(s, "pad_top", pad);
    const std::optional<double> pw = number(panel, "w"), ph = number(panel, "h");
    for(size_t i = 0; i < ch->size(); i++) {
        const json& c = (*ch)[i];
        if(!c.is_object()) continue;
        if(const std::string al = jstr(c, "align", "top_left"); al != "top_left") continue;
        // the places it takes: its own, and the "from" / "to" of an animation of its x / y
        auto places = [&](const char* k) {
            std::vector<double> v{ number(c, k).value_or(0) };
            if(const json* an = jget(c, "animate"))
                for(const json& a : an->is_array() ? *an : json::array({ *an }))
                    if(a.is_object() && jstr(a, "prop", "") == k)
                        for(const char* e : { "from", "to" }) if(const auto x = number(a, e)) v.push_back(*x);
            return std::make_pair(*std::min_element(v.begin(), v.end()), *std::max_element(v.begin(), v.end()));
        };
        const auto [x0, x1] = places("x");
        const auto [y0, y1] = places("y");
        double out = std::max(-(left + x0), -(top + y0));
        if(const auto cw = number(c, "w"); cw && pw) out = std::max(out, left + x1 + *cw - *pw);
        if(const auto chh = number(c, "h"); chh && ph) out = std::max(out, top + y1 + *chh - *ph);
        if(out > N)
            advise(path + ".children[" + std::to_string(i) + "] (" + jstr(c, "type", "panel") + ")",
                   "reaches " + std::to_string(static_cast<long long>(std::ceil(out))) + " px outside its panel, which shows " +
                       std::to_string(static_cast<long long>(N)) + " (\"overflow\"): the part beyond is cut and cannot be pressed - "
                       "make \"overflow\" larger or move it in");
    }
}

// "pivot_x" / "pivot_y": the point a widget turns and grows around (ui_style.cpp parse_pivot) - a number (px) or a
// percent ("50%"). Kept to +-10000 px, +-1000 %. On a widget that neither turns nor grows it does nothing: advice.
void Checker::check_pivot(const std::string& where, const std::string& type, const json& w)
{
    bool any = false;
    for(const char* k : { "pivot_x", "pivot_y" }) {
        const json* v = jget(w, k);
        if(!v) continue;
        any = true;
        double n = 0, lim = 10000;
        std::string unit = " px";
        bool ok = v->is_number();
        if(ok) n = v->get<double>();
        else if(v->is_string()) {
            const std::string& s = v->get_ref<const std::string&>();
            char* end = nullptr;
            if(s.size() > 1 && s.back() == '%') n = std::strtod(s.c_str(), &end);
            ok = end && end != s.c_str() && end == s.c_str() + s.size() - 1 && std::isfinite(n);
            lim = 1000; unit = " %";
        }
        if(!ok) add(where, std::string(k) + ": a number (px) or a percent (\"50%\") - the centre is used");
        else if(std::fabs(n) > lim) advise(where, std::string(k) + " " + json_text(*v) + " is outside -" + std::to_string(static_cast<int>(lim)) + " .. " + std::to_string(static_cast<int>(lim)) + unit + " - the device uses " + std::to_string(static_cast<int>(n < 0 ? -lim : lim)) + unit);
    }
    if(!any) return;
    bool turns = type == "image" && (w.contains("rotation") || w.contains("zoom"));
    if(const json* an = jget(w, "animate"))
        for(const json& a : an->is_array() ? *an : json::array({ *an })) {
            const std::string preset = a.is_string() ? a.get<std::string>() : a.is_object() ? jstr(a, "preset", "") : "";
            const std::string prop = a.is_object() ? jstr(a, "prop", preset == "spin" ? "rotation" : "") : preset == "spin" ? "rotation" : "";
            if(prop == "rotation" || prop == "zoom") turns = true;
        }
    if(!turns) advise(where, "pivot_x / pivot_y: the widget neither turns nor grows (no rotation or zoom of an image, no rotation or zoom of \"animate\"): the pivot does nothing");
}

bool Checker::system_screen(const std::string& s) const
{
    if(s == "__system") return true;
    if(s.rfind("__system_driver_", 0) == 0) return driver_pages.count(s) > 0;
    return s.rfind("__system_", 0) == 0 && s.size() > 9;          // (which pages exist depends on the device)
}

// The colours of a widget and of its styles (style.bg_color, a meter's needle_color, ...): one the runtime cannot read
// is drawn as a colour of its own, unsaid (as the designer, model_problems.js). A shape's / line's fill, empty_fill and
// stroke: check_shape. Not "bind" (colour maps: above) nor the actions.
void Checker::check_colours(const std::string& where, const std::string& type, const json& o, const std::string& at, bool top)
{
    for(auto it = o.begin(); it != o.end(); ++it) {
        const std::string& k = it.key();
        const json& v = it.value();
        if(k == "children" || k == "bind" || k.rfind("on_", 0) == 0 || v.is_null()) continue;
        if(v.is_object()) { check_colours(where, type, v, at + k + ".", false); continue; }
        const bool paint = k == "fill" || k == "empty_fill" || k == "stroke";
        const bool colour = paint || k == "color" || (k.size() > 6 && k.compare(k.size() - 6, 6, "_color") == 0);
        if(!colour || (top && paint && (type == "shape" || type == "line"))) continue;
        const std::string t = v.is_string() ? v.get<std::string>() : "";
        if(!v.is_string() || (!(paint && t == "none") && !color_valid(t)))
            add(where, at + k + ": " + json_text(v) + " is not a colour (\"#rrggbb\", \"#rgb\" or a palette name" + (paint ? std::string(" or \"none\")") : std::string(")")));
    }
}

// A shape and a line: the points, the dashes, the colours (the values of the table: check_values).
void Checker::check_shape(const std::string& where, const std::string& type, const json& w)
{
    const bool polygon = type == "shape" && jstr(w, "shape", "rect") == "polygon";
    const json* pts = jget(w, "points");
    size_t good = 0;
    bool outside = false;
    auto number = [&](const char* k) { const json* v = jget(w, k); return v && v->is_number() ? std::optional<double>(v->get<double>()) : std::nullopt; };
    const auto w_box = number("w"), h_box = number("h");
    if(pts && pts->is_array()) {
        for(size_t i = 0; i < pts->size(); i++) {
            const json& p = (*pts)[i];
            if(!p.is_array() || p.size() != 2 || !p[0].is_number() || !p[1].is_number()) { add(where, "points[" + std::to_string(i) + "] is not [x, y]"); continue; }
            good++;
            const double x = p[0].get<double>(), y = p[1].get<double>();
            if(x < 0 || y < 0 || (w_box && x > *w_box) || (h_box && y > *h_box)) outside = true;
        }
    }
    else if(pts && !polygon) add(where, "points is a list of [x, y]");
    // (a list of 3 or more with a bad point: that point is named above - fixed, it makes 3)
    if(polygon && (!pts || !pts->is_array() || pts->size() < 3)) add(where, "polygon needs \"points\" with at least 3 [x, y]");
    if(type == "shape" && outside && (w_box || h_box))
        advise(where, "points outside w / h are drawn, but taps and the designer's box cover w / h only");
    if(const json* d = jget(w, "stroke_dasharray")) {
        bool ok = d->is_array(), any = false;
        if(ok) for(const json& v : *d) { if(!v.is_number() || v.get<double>() < 0) ok = false; else if(v.get<double>() > 0) any = true; }
        if(!ok) add(where, "stroke_dasharray is a list of numbers, 0 or more: [dash, gap, ...]");
        else if(!d->empty() && !any) add(where, "stroke_dasharray: all zeros draws no line (the runtime ignores it)");
    }
    for(const char* k : { "fill", "empty_fill", "stroke" }) {
        const json* c = jget(w, k);
        if(!c || (type == "line" && std::string(k) != "stroke")) continue;
        const std::string t = c->is_string() ? c->get<std::string>() : "";
        if(!c->is_string() || (t != "none" && !color_valid(t))) add(where, std::string(k) + ": " + json_text(*c) + " is not a colour (\"#rrggbb\", \"#rgb\", a palette name or \"none\")");
    }
    if(type == "line") if(const json* st = jget(w, "style"); st && st->is_object())
        for(const char* k : { "line_color", "line_width", "line_rounded" })
            if(st->contains(k)) add(where, std::string("style.") + k + " no longer draws a line: use stroke / stroke_width / stroke_linecap: \"round\"");
    // the widget's own box (bg_*, border_*, outline_*, shadow_*, radius) is drawn behind the shape, in each state
    if(type == "shape")
        for(const char* sel : { "style", "style_pressed", "style_checked", "style_disabled", "style_focused" })
            if(const json* st = jget(w, sel); st && st->is_object())
                for(auto it = st->begin(); it != st->end(); ++it) {
                    const std::string& k = it.key();
                    if(k == "radius" || k.rfind("bg_", 0) == 0 || k.rfind("border_", 0) == 0 || k.rfind("outline_", 0) == 0 || k.rfind("shadow_", 0) == 0)
                        advise(where, std::string("a shape is drawn by fill / stroke / rx: ") + sel + "." + k + " styles a box behind the shape, not the shape");
                }
}

void Checker::check_widget(const json& w, const std::string& path, bool screen)
{
    const json& S = schema();
    static const std::set<std::string> common = str_set(S["common"]), selectors = str_set(S["selectors"]), events = str_set(S["events"]);
    static const std::set<std::string> any = str_set(S["widget"]), screen_keys = str_set(S["screen"]);
    if(!w.is_object()) { add(path, "a widget is an object { \"type\": ... }"); return; }
    if(w.contains("on_press") && w.contains("on_release")) held_buttons = true;
    std::string type = screen ? "" : jstr(w, "type", "");
    // another name of a type that the runtime builds ("obj", "container": a panel - D8): advice, checked as that type
    std::string alias;
    if(const json& ta = S["type_alias"]; !screen && ta.contains(type)) { alias = type; type = ta[type].get<std::string>(); }
    const std::string where = screen ? path : path + " (" + (type.empty() ? "?" : type) + ")";
    std::set<std::string> own;
    if(!screen) {
        if(type.empty()) { add(where, "no \"type\""); return; }
        if(!S["types"].contains(type)) { add(where, "unknown widget type \"" + type + "\""); return; }
        if(!alias.empty()) advise(where, "type \"" + alias + "\": write \"" + type + "\" (another name of it)");
        own = str_set(S["types"][type]);
    }
    for(auto it = w.begin(); it != w.end(); ++it) {
        const std::string& k = it.key();
        const json& v = it.value();
        if(k.empty() || k[0] == '_' || k[0] == '/') continue;                // "_note", "//": comments
        if(selectors.count(k)) check_style(where, k, v);
        else if(events.count(k)) { if(screen) add(where, "unknown key \"" + k + "\""); else check_actions(where, k, v); }
        else if(k == "bind") { if(screen) add(where, "unknown key \"bind\""); else check_bind(where, v, w); }
        else if(!(common.count(k) || own.count(k) || (screen ? screen_keys.count(k) : any.count(k))))
            add(where, "unknown key \"" + k + "\" (ignored by the runtime)");
    }
    // A level needs users: without "users" it is not looked at - and all of them start to act
    // the day "users" is added. Said once, with the place of the first.
    if(!has_users && !level_said && jnum(w, "level", 0) > 0) {
        level_said = true;
        add(where, "\"level\" does nothing: the project has no \"users\" (everybody may do everything). Every \"level\" of the project starts to act when \"users\" is added");
    }
    // (a screen below the level always opens the login screen: there is nothing to choose)
    if(screen && w.contains("level_deny")) add(where, "\"level_deny\" is for widgets; a screen with a \"level\" opens the login screen");
    if(screen) return;

    if(const json* an = jget(w, "animate")) check_animate(where, type, *an);
    check_pivot(where, type, w);
    // a textarea writes its tag at every change (every key): on a PLC's tag every key is a write to the PLC (#452)
    if(type == "textarea")
        if(const json* b = jget(w, "bind")) {
            std::string plc;
            auto look = [&](const std::string& kind, const json& spec) {
                const json* t = spec.is_string() ? &spec : spec.is_object() ? jget(spec, "tag") : nullptr;
                if(plc.empty() && t && t->is_string() && device_tags.count(t->get<std::string>()) && bind_writes(w, kind, spec)) plc = t->get<std::string>();
            };
            if(b->is_string()) look("", *b);
            else if(b->is_object()) for(auto k = b->begin(); k != b->end(); ++k) look(k.key(), k.value());
            if(!plc.empty())
                advise(where, "textarea on \"" + plc + "\", a tag of a PLC: use a data display with \"input\": true: a textarea writes the tag at every change");
        }
    // "usability" of a widget (#368, usability.cpp): { "danger": true / false, "skip": [rules] }
    if(const json* u = jget(w, "usability")) {
        if(!u->is_object()) add(where, "usability: { \"danger\": true, \"skip\": [\"small\"] }");
        else {
            unknown_keys(where, *u, "widget_usability", "usability");
            if(const json* d = jget(*u, "danger"); d && !d->is_boolean()) add(where, "usability: \"danger\" is true or false");
            usability_skip(*this, where, *u);
        }
    }
    // "held_feedback" of a held button (held_feedback.hpp): a tag, or { "tag", "after_ms", "enabled" }; false = off
    if(const json* hf = jget(w, "held_feedback"); hf && !(hf->is_boolean() && !hf->get<bool>())) {
        // a tag that the screen on the template gives ("${...}"): the runtime does not check it (held_feedback.hpp)
        auto held_tag = [&](const json& t) {
            if(t.get<std::string>().find("${") != std::string::npos)
                advise(where, "held_feedback: not checked: held_feedback with a template parameter (\"" + t.get<std::string>() + "\") - name the tag itself");
            else need_tag(where, "held_feedback", t);
        };
        if(hf->is_object()) {
            unknown_keys(where, *hf, "held_feedback", "held_feedback");
            const json* t = jget(*hf, "tag");
            if(!t || !t->is_string()) add(where, "held_feedback: no \"tag\" (the tag that says the PLC's jog is active)");
            else held_tag(*t);
            check_values(where, *hf, "held_feedback", "held_feedback");      // (after_ms: 0 .. 3600000 ms)
            if(const json* en = jget(*hf, "enabled"); en && !en->is_boolean()) add(where, "held_feedback: \"enabled\" is true or false");
        }
        else if(hf->is_string()) held_tag(*hf);
        else add(where, "held_feedback: a tag, or { \"tag\", \"after_ms\", \"enabled\" } (false: off)");
        if(!jget(w, "on_press") || !jget(w, "on_release"))
            add(where, "held_feedback: the widget is not a held button (it needs on_press and on_release): nothing is checked");
        else if(!has_alarms)
            advise(where, "held_feedback: the project has no \"alarms\": the alarm \"ON while nobody holds the button\" cannot be raised");
    }
    // the objects inside a widget - the series of a chart, the lines of a trend, the columns of a table, the zones of
    // a meter, the "labels" of the widgets that show texts of their own: their keys (known_keys, one table). A
    // misspelled "colour" of a series or "emtpy" of the labels did nothing, and was not said (review 5, FR11).
    {
        auto rows = [&](const char* key, const char* place) {
            const json* l = jget(w, key);
            if(l && l->is_array()) for(size_t i = 0; i < l->size(); i++) unknown_keys(where, (*l)[i], place, std::string(key) + "[" + std::to_string(i) + "]");
        };
        if(type == "chart") rows("series", "chart.series");
        if(type == "trend") { rows("tags", "trend.tags"); rows("limits", "trend.limits"); }
        if(type == "table") rows("columns", "table.columns");
        if(type == "meter") rows("zones", "meter.zones");
        const std::set<std::string>& labels = known_keys((type == "alarm_banner" ? std::string("alarm_list") : type) + ".labels");
        if(const json* l = jget(w, "labels"); l && l->is_object() && !labels.empty())
            for(auto k = l->begin(); k != l->end(); ++k) {
                if(k.key().empty() || k.key()[0] == '_' || labels.count(k.key())) continue;
                if((type == "alarm_list" || type == "alarm_banner") && k.key().rfind("severity.", 0) == 0) continue;     // (the word of a severity)
                add(where, "labels: unknown key \"" + k.key() + "\" (ignored by the runtime)");
            }
    }
    // a checkable button bound to a tag writes it when pressed: a "toggle" of the same tag on
    // the same press turns it back, so nothing happens
    if(type == "button" && jbool(w, "checkable", false))
        if(const json* b = jget(w, "bind"); b && b->is_object())
            if(const json* ck = jget(*b, "checked")) {
                const std::string t = ck->is_string() ? ck->get<std::string>() : jstr(*ck, "tag", "");
                for(const char* ev : { "on_click", "on_press", "on_release" })
                    if(const json* acts = jget(w, ev)) {
                        const json list = acts->is_array() ? *acts : json::array({ *acts });
                        for(const json& a : list)
                            if(a.is_object() && jstr(a, "action", "") == "toggle" && jstr(a, "tag", "") == t && !t.empty())
                                add(where, std::string(ev) + ": toggles \"" + t + "\", which the button already writes (checkable + bind checked): the two cancel out; leave out the toggle");
                    }
            }
    for(const char* k : { "text", "placeholder" }) if(const json* v = jget(w, k)) text_id(where, k, *v);
    if(const json* o = jget(w, "options"); o && o->is_array()) for(const json& v : *o) text_id(where, "options", v);
    if(const json* l = jget(w, "labels"); l && l->is_object()) for(auto it = l->begin(); it != l->end(); ++it) text_id(where, "labels." + it.key(), it.value());
    // texts by value: "bind": { "text": { "tag": ..., "map": { "1": "@running", "default": "@stopped" } } }
    if(const json* b = jget(w, "bind"); b && b->is_object())
        if(const json* tb = jget(*b, "text"); tb && tb->is_object())
            if(const json* map = jget(*tb, "map"); map && map->is_object())
                for(auto it = map->begin(); it != map->end(); ++it) text_id(where, "bind.text.map." + it.key(), it.value());
    if(type == "image") {
        need_image(where, "src", jstr(w, "src", ""));
        // JPEG / BMP: their own size only
        auto own_size = [](const std::string& f) {
            std::string ext = fs::u8path(f).extension().generic_u8string();
            for(char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return ext == ".jpg" || ext == ".jpeg" || ext == ".bmp";
        };
        std::string plain = own_size(jstr(w, "src", "")) ? jstr(w, "src", "") : "";
        if(const json* b = jget(w, "bind"); b && b->is_object())
            if(const json* sb = jget(*b, "src"); sb && sb->is_object())
                if(const json* map = jget(*sb, "map"); map && map->is_object())
                    for(auto it = map->begin(); it != map->end(); ++it) if(it.value().is_string() && own_size(it.value().get<std::string>())) plain = it.value().get<std::string>();
        if(!plain.empty())
            for(const char* k : { "fit", "zoom", "rotation" })
                if(w.contains(k)) add(where, std::string(k) + ": only for PNG (\"" + plain + "\" is shown in its own size; make the file the size it is shown in, or use a PNG)");
        // pictures by value: "bind": { "src": { "tag": ..., "map": { "0": "a.png", "default": "b.png" } } }
        if(const json* b = jget(w, "bind"); b && b->is_object())
            if(const json* sb = jget(*b, "src"); sb && sb->is_object())
                if(const json* map = jget(*sb, "map"); map && map->is_object())
                    for(auto it = map->begin(); it != map->end(); ++it) if(it.value().is_string()) need_image(where, "bind.src.map." + it.key(), it.value().get<std::string>());
    }
    if(type == "chart") if(const json* ser = jget(w, "series"); ser && ser->is_array())
        for(const json& s : *ser) need_tag(where, "series", s.is_object() ? s.value("tag", json("")) : s);
    if(type == "numeric_display") check_format(where, "format", jget(w, "format"));
    auto range = [&](const char* lo, const char* hi, bool equal_ok) {
        if(w.contains(lo) && w.contains(hi) && w[lo].is_number() && w[hi].is_number()
           && (equal_ok ? w[hi].get<double>() < w[lo].get<double>() : w[hi].get<double>() <= w[lo].get<double>()))
            add(where, std::string(hi) + " has to be above " + lo);
    };
    // (numeric_display: the limits of what can be typed in - max under min took every entry to a limit, unsaid)
    if(type == "chart" || type == "trend" || type == "meter" || type == "bar" || type == "slider" || type == "arc" || type == "shape"
       || type == "numeric_display") range("min", "max", false);
    // (trend range_s: 60 s at least; bar_chart bars 1 .. 48, bucket_s 60 .. 86400, mode, start; alarm_list mode;
    // alarm_summary sort, days 1 or more; log_view min_level)
    check_values(where, w, "widget:" + type);
    if(type == "shape" || type == "line") check_shape(where, type, w);
    check_colours(where, type, w, "", true);
    if(type == "panel") check_overflow(where, path, w);
    if(type == "alarm_list") {
        if(const json* cl = jget(w, "columns"); cl && cl->is_array())
            for(const json& col : *cl) {
                const std::string n = col.is_string() ? col.get<std::string>() : "";
                bool known = false;
                std::string all;
                for(const char* c : kAlarmListColumns) { known = known || n == c; all += (all.empty() ? "" : ", ") + std::string(c); }
                if(!known) add(where, "columns: \"" + n + "\" is not one of " + all);
            }
    }
    if(type == "trend") {
        if(const json* ll = jget(w, "limits"); ll && !ll->is_array()) add(where, "limits is a list of { \"value\", \"label\", \"color\" }");
        else if(ll) for(size_t i = 0; i < ll->size(); i++) {
            const json& l = (*ll)[i];
            const std::string at = "limits[" + std::to_string(i) + "]";
            const json* v = l.is_object() ? jget(l, "value") : nullptr;
            if(!v || !v->is_number()) { add(where, at + ": no \"value\" (a number): no line is drawn"); continue; }
            check_colours(where, type, l, at + ".", false);
            if(const json* t = jget(l, "label")) text_id(where, at + ".label", *t);
            // (one of min / max alone is not used: the range is that of the data and the limits)
            const json *lo = jget(w, "min"), *hi = jget(w, "max");
            if(lo && hi && lo->is_number() && hi->is_number() && hi->get<double>() > lo->get<double>()
               && (v->get<double>() < lo->get<double>() || v->get<double>() > hi->get<double>()))
                add(where, at + ": value " + json_text(*v) + " is not between min and max: no line is drawn");
        }
        const std::string g = jstr(w, "group", "");
        auto it = groups.find(g);
        if(it == groups.end()) add(where, g.empty() ? "no \"group\" (a data log group)" : "unknown data log group \"" + g + "\"");
        else if(const json* tl = jget(w, "tags"); tl && tl->is_array()) {
            for(const json& t : *tl) {
                const std::string n = t.is_string() ? t.get<std::string>() : t.is_object() ? jstr(t, "tag", "") : "";
                if(!it->second.empty() && !it->second.count(n)) add(where, "data log group \"" + g + "\" does not record \"" + n + "\"");
            }
        }
    }
    if(type == "bar_chart") {
        const std::string g = jstr(w, "group", ""), t = jstr(w, "tag", "");
        auto it = groups.find(g);
        if(it == groups.end()) add(where, g.empty() ? "no \"group\" (a data log group)" : "unknown data log group \"" + g + "\"");
        else if(t.empty()) add(where, "no \"tag\" (a tag of the data log group)");
        else if(!it->second.empty() && !it->second.count(t)) add(where, "data log group \"" + g + "\" does not record \"" + t + "\"");
        if(const json* tg = jget(w, "target"); tg && (tg->is_string() || tg->is_object())) need_tag(where, "target", tg->is_string() ? *tg : tg->value("tag", json("")));
    }
    if(type == "recipe_table") {
        const std::string b = jstr(w, "book", "");
        if(!books.count(b) && !(b.empty() && books.size() == 1)) add(where, b.empty() ? "no \"book\" (a recipe book)" : "unknown recipe book \"" + b + "\"");
    }
    if((type == "alarm_list" || type == "alarm_banner" || type == "alarm_summary") && !has_alarms) add(where, "the project has no \"alarms\"");
    if(type == "xy_chart") {
        for(const char* k : { "x_tag", "y_tag" }) { if(w.contains(k)) need_tag(where, k, w[k]); else add(where, std::string("no \"") + k + "\""); }
        if(w.contains("clear_tag")) need_tag(where, "clear_tag", w["clear_tag"]);
        if(const json* ser = jget(w, "series")) {
            if(!ser->is_array()) add(where, "series: a list is needed");
            else for(size_t i = 0; i < ser->size(); i++) {
                const json& s = (*ser)[i];
                const std::string at = "series[" + std::to_string(i) + "]";
                if(!s.is_object()) { add(where, at + ": { \"x_tag\", \"y_tag\" } is needed"); continue; }
                for(auto k = s.begin(); k != s.end(); ++k) {
                    if(k.key() == "x_tag" || k.key() == "y_tag") need_tag(where, at + "." + k.key(), k.value());
                    else if(!known_keys("xy_chart.series").count(k.key())) add(where, at + ": unknown key \"" + k.key() + "\"");
                }
                if(!s.contains("x_tag") || !s.contains("y_tag")) add(where, at + ": x_tag and y_tag are needed");
            }
        }
        for(const char* a : { "x", "y" }) {
            const std::string lo = std::string(a) + "_min", hi = std::string(a) + "_max";
            if(w.contains(lo) && w.contains(hi) && w[lo].is_number() && w[hi].is_number() && !(w[hi].get<double>() > w[lo].get<double>()))
                add(where, hi + " has to be above " + lo);
        }
    }
    if(type == "table") {
        if(const json* cl = jget(w, "columns"); cl && !cl->is_array()) add(where, "columns: a list is needed");
        if(const json* rw = jget(w, "rows")) {
            if(!rw->is_array()) add(where, "rows: a list of rows is needed");
            else for(size_t r = 0; r < rw->size(); r++) {
                const json& row = (*rw)[r];
                const std::string at = "rows[" + std::to_string(r) + "]";
                if(!row.is_array()) { add(where, at + ": a list of cells is needed"); continue; }
                for(size_t i = 0; i < row.size(); i++) {
                    const json& cell = row[i];
                    if(!cell.is_object()) continue;
                    const std::string cat = at + "[" + std::to_string(i) + "]";
                    if(!cell.contains("tag")) { add(where, cat + ": a cell is a text or { \"tag\": ... }"); continue; }
                    need_tag(where, cat, cell["tag"]);
                    check_format(where, cat + ".format", jget(cell, "format"));
                    for(auto k = cell.begin(); k != cell.end(); ++k)
                        if(!known_keys("table.cell").count(k.key())) add(where, cat + ": unknown key \"" + k.key() + "\"");
                }
            }
        }
    }
    if(type == "log_view") {
        const std::string src = jstr(w, "source", "system");
        if(src == "data") {
            const std::string g = jstr(w, "group", "");
            auto it = groups.find(g);
            if(it == groups.end()) add(where, g.empty() ? "no \"group\" (a data log group)" : "unknown data log group \"" + g + "\"");
            else if(const json* cl = jget(w, "columns"); cl && cl->is_array() && !it->second.empty())
                for(const json& c : *cl) {
                    const std::string n = c.is_string() ? c.get<std::string>() : "";
                    if(n != "time" && !it->second.count(n)) add(where, "data log group \"" + g + "\" does not record \"" + n + "\"");
                }
        }
        else if(src == "system" || src == "operation") {
            if(!log_sections.count(src)) add(where, "the project has no \"" + src + "_log\" (nothing is recorded to show)");
            static const std::set<std::string> sys{ "time", "level", "source", "message", "count" }, op{ "time", "user", "screen", "kind", "target", "old", "new" };
            if(const json* cl = jget(w, "columns"); cl && cl->is_array())
                for(const json& c : *cl) {
                    const std::string n = c.is_string() ? c.get<std::string>() : "";
                    if(!(src == "system" ? sys : op).count(n)) add(where, "the " + src + " log has no column \"" + n + "\"");
                }
        }
        else add(where, "source: \"" + src + "\" is not system, operation or data");
        if(w.contains("filter_tag")) need_tag(where, "filter_tag", w["filter_tag"]);
    }
}

void Checker::walk(const json& w, const std::string& path, bool screen, int depth)
{
    check_widget(w, path, screen);
    if(!w.is_object()) return;
    const json* ch = jget(w, "children");
    if(!ch) return;
    if(!ch->is_array()) { add(path, "\"children\" is not an array"); return; }
    // (the runtime does not build such a screen; and this walk calls itself once per level too)
    if(depth >= kMaxWidgetDepth && !ch->empty()) {
        add(path, "\"children\": widgets are nested deeper than " + std::to_string(kMaxWidgetDepth) + " levels (the screen is not built)");
        return;
    }
    for(size_t i = 0; i < ch->size(); i++) walk((*ch)[i], (path.empty() ? std::string() : path + ".") + "children[" + std::to_string(i) + "]", false, depth + 1);
}

// ================================================================ the screens of a project

// ---- the screens: read them all first (their names are needed for goto / popup)
void read_screens(Checker& c, const json& root, const std::string& pj, std::vector<Screen>& screens, std::vector<std::string>* screen_names)
{
    const json* sl = jget(root, "screens");
    if(!sl || !sl->is_array() || sl->empty()) c.add("screens", "the project has no screens");
    else for(size_t i = 0; i < sl->size(); i++) {
        const json& s = (*sl)[i];
        if(s.is_string()) {
            if(!c.inside(s.get<std::string>())) continue;        // (said by check_files_and_display; nothing outside the project is read)
            json def = c.read(s.get<std::string>());
            if(!def.is_null()) screens.push_back({ s.get<std::string>(), std::move(def) });
        }
        else if(s.is_object()) screens.push_back({ pj, s });
        else c.add("screens[" + std::to_string(i) + "]", "neither a file name nor a screen object");
    }
    for(const Screen& s : screens) {
        c.file = s.file;
        if(!s.def.is_object()) { c.add("", "a screen is an object { \"name\": ..., \"children\": [...] }"); continue; }
        const std::string n = jstr(s.def, "name", "");
        if(n.empty()) c.add("", "the screen has no \"name\"");
        else if(!c.screens.insert(n).second) c.add("", "screen name \"" + n + "\" is used twice");
        else if(screen_names) screen_names->push_back(n);
        if(jbool(s.def, "popup", false)) c.popups.insert(n);
    }
    // the screens of the system settings can be gone to as well: "__system" (the menu), "__system_<page>"
    // (the pages the runtime has; a driver's page only for a driver of this project)
    for(const std::string& k : driver_names(jget(root, "drivers"))) {
        std::string id = "__system_driver_";
        for(char ch : k) id += std::isalnum(static_cast<unsigned char>(ch)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(ch))) : '_';
        c.driver_pages.insert(id);
    }
    // a popup larger than the display: centred and cut, its buttons (its only way out) may be off the screen
    {
        const json* dp = jget(root, "display");
        const double dw = dp ? jnum(*dp, "width", 800) : 800, dh = dp ? jnum(*dp, "height", 480) : 480;
        for(const Screen& s : screens) {
            if(!s.def.is_object() || !jbool(s.def, "popup", false)) continue;
            c.file = s.file;
            const double pw = s.def.contains("w") && s.def["w"].is_number() ? s.def["w"].get<double>() : 0;
            const double ph = s.def.contains("h") && s.def["h"].is_number() ? s.def["h"].get<double>() : 0;
            if(pw > dw || ph > dh) c.add("", "the popup (" + std::to_string(static_cast<int>(pw)) + " x " + std::to_string(static_cast<int>(ph)) + ") is larger than the display ("
                                           + std::to_string(static_cast<int>(dw)) + " x " + std::to_string(static_cast<int>(dh)) + "): its edges, and maybe its close button, are cut off");
        }
        // A widget a person presses under the corner sign ("No connection", "Not sent": badge.cpp, the top right, 44 px on a
        // display under 600 px wide, else 48): while a device is away a touch there opens or folds the sign and never
        // reaches the widget (#722). Advice, for a widget of a screen placed by x / y at the top left or the top right.
        const json* dl = jget(root, "drivers");
        if(dl && dl->is_array() && !dl->empty()) {
            const double side = dw < 600 ? 44 : 48;
            static const std::set<std::string> takes{ "button", "switch", "checkbox", "slider", "arc", "dropdown", "roller", "textarea" };
            // a screen with a "comm_badge" widget (or a template with one) has the sign there, not in the corner
            std::function<bool(const json*)> has_place = [&](const json* ch) {
                if(!ch || !ch->is_array()) return false;
                // (one that is hidden, or too small for the symbol, is no place: badge.cpp, room_for_symbol)
                auto small = [](const json& w, const char* k) { const json* v = jget(w, k); return v && v->is_number() && v->get<double>() < 24; };
                for(const json& w : *ch) {
                    if(!w.is_object() || jbool(w, "hidden", false)) continue;
                    if(jstr(w, "type", "") == "comm_badge" ? !small(w, "w") && !small(w, "h") : has_place(jget(w, "children"))) return true;
                }
                return false;
            };
            for(const Screen& s : screens) {
                if(!s.def.is_object() || jbool(s.def, "popup", false)) continue;
                if(has_place(jget(s.def, "children"))) continue;
                // (the whole chain of templates: a template's template draws on this screen too - #969)
                bool placed = false;
                std::set<std::string> seen;
                for(std::string tpl = jstr(s.def, "template", ""); !tpl.empty() && !placed && seen.insert(tpl).second && seen.size() <= 9;) {
                    const Screen* t = nullptr;
                    for(const Screen& sc : screens) if(sc.def.is_object() && jstr(sc.def, "name", "") == tpl) { t = &sc; break; }
                    if(!t) break;
                    placed = has_place(jget(t->def, "children"));
                    tpl = jstr(t->def, "template", "");
                }
                if(placed) continue;
                const json* ch = jget(s.def, "children");
                if(!ch || !ch->is_array()) continue;
                c.file = s.file;
                for(size_t i = 0; i < ch->size(); i++) {
                    const json& w = (*ch)[i];
                    if(!w.is_object()) continue;
                    const std::string type = jstr(w, "type", "");
                    bool presses = takes.count(type) > 0 || ((type == "numeric_display" || type == "text_display") && jbool(w, "input", false)) || type == "password_display";
                    for(auto it = w.begin(); !presses && it != w.end(); ++it) presses = it.key().rfind("on_", 0) == 0;
                    if(!presses) continue;
                    const json *x = jget(w, "x"), *y = jget(w, "y"), *ww = jget(w, "w"), *hh = jget(w, "h");
                    if((x && !x->is_number()) || (y && !y->is_number()) || !ww || !ww->is_number() || !hh || !hh->is_number()) continue;
                    const std::string align = jstr(w, "align", "top_left");
                    const double wv = ww->get<double>(), hv = hh->get<double>(), xv = x ? x->get<double>() : 0, top = y ? y->get<double>() : 0;
                    double left;
                    if(align == "top_left") left = xv;
                    else if(align == "top_right") left = dw - wv + xv;
                    else continue;
                    if(left < dw && left + wv > dw - side && top < side && top + hv > 0)
                        c.advise("children[" + std::to_string(i) + "] (" + type + ")", "the corner sign of the runtime (\"No connection\", \"Not sent\": the top right, " +
                                 std::to_string(static_cast<int>(side)) + " x " + std::to_string(static_cast<int>(side)) + " px) lies over it while a device is away - a touch there opens the sign, "
                                 "not this widget: keep it " + std::to_string(static_cast<int>(side)) + " px away from the top right corner, or give the sign a place on the screen (a \"comm_badge\" widget)");
                }
            }
        }
    }
}

// ---- templates: a screen built on another one
void check_templates(Checker& c, const std::vector<Screen>& screens)
{
    std::map<std::string, const json*> by_name;
    for(const Screen& s : screens) if(s.def.is_object()) by_name.emplace(jstr(s.def, "name", ""), &s.def);
    // the "${name}" in the texts of a widget tree
    std::function<void(const json&, std::set<std::string>&)> placeholders = [&](const json& j, std::set<std::string>& out) {
        if(j.is_string()) {
            const std::string& t = j.get_ref<const std::string&>();
            for(size_t a = t.find("${"); a != std::string::npos; a = t.find("${", a + 2)) {
                const size_t b = t.find('}', a + 2);
                if(b == std::string::npos) break;
                out.insert(t.substr(a + 2, b - a - 2));
            }
        }
        else if(j.is_structured()) for(const json& x : j) placeholders(x, out);
    };
    for(const Screen& s : screens) {
        if(!s.def.is_object()) continue;
        c.file = s.file;
        const std::string name = jstr(s.def, "name", "");
        const json* t = jget(s.def, "template");
        const json* args = jget(s.def, "template_args");
        if(args && !t) c.add("", "template_args without \"template\"");
        if(args && !args->is_object()) c.add("template_args", "an object { \"name\": value }");
        if(!t) continue;
        if(!t->is_string() || t->get<std::string>().empty()) { c.add("template", "the name of a screen"); continue; }
        // up the chain: every template there is, until one is missing or met twice
        std::set<std::string> wanted, seen{ name };
        bool ok = true;
        for(std::string next = t->get<std::string>(); !next.empty();) {
            auto it = by_name.find(next);
            if(next == name && seen.size() == 1) { c.add("template", "a screen is not its own template"); ok = false; break; }
            if(it == by_name.end()) { c.add("template", "unknown screen \"" + next + "\""); ok = false; break; }
            if(!seen.insert(next).second) { c.add("template", "the templates form a ring (" + next + ")"); ok = false; break; }
            if(jbool(*it->second, "popup", false)) { c.add("template", "\"" + next + "\" is a popup"); ok = false; break; }
            if(seen.size() > 9) { c.add("template", "more than 8 templates on top of each other"); ok = false; break; }
            if(const json* ch = jget(*it->second, "children")) placeholders(*ch, wanted);
            const json* up = jget(*it->second, "template");
            next = up && up->is_string() ? up->get<std::string>() : "";
        }
        if(!ok) continue;
        wanted.erase("screen");
        if(args && args->is_object()) {
            for(auto a = args->begin(); a != args->end(); ++a) {
                if(a.key().empty() || a.key()[0] == '_') continue;
                if(!(a.value().is_string() || a.value().is_number() || a.value().is_boolean())) c.add("template_args", "\"" + a.key() + "\" is a text, a number or true / false");
                c.text_id("template_args", a.key(), a.value());
                if(!wanted.count(a.key()) && a.key() != "screen") c.add("template_args", "\"" + a.key() + "\" is not used by the template");
                wanted.erase(a.key());
            }
        }
        for(const std::string& w : wanted) c.add("template", "\"" + t->get<std::string>() + "\" has ${" + w + "}, which \"template_args\" does not give (it is shown as nothing)");
    }
}

} // namespace check_detail
} // namespace hml
