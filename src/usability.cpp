// Usability check (#368): see usability.hpp and docs/superpowers/specs/2026-12-13-usability-check-design.md.
#include "usability.hpp"
#include "alarm.hpp"
#include "project.hpp"
#include "ui_internal.hpp"
#include "src/misc/lv_text_private.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

namespace hml {

// ---------------------------------------------------------------- limits

int UsabilityLimits::px(double mm) const { return static_cast<int>(std::lround(mm * dpi / 25.4)); }

UsabilityLimits UsabilityLimits::from(const json& project)
{
    UsabilityLimits l;
    if(const json* d = jget(project, "display"); d && d->is_object() && jget(*d, "dpi")) {
        const double dpi = jnum(*d, "dpi", 130);
        if(dpi >= 50 && dpi <= 600) { l.dpi = dpi; l.dpi_set = true; }    // (as project.cpp takes it)
    }
    const json* u = jget(project, "usability");
    if(!u || !u->is_object()) return l;
    l.gloves = jbool(*u, "gloves", false);
    if(l.gloves) { l.touch_mm = 11.0; l.touch_text_mm = 18.8; }            // (56 x 96 px at 130 dpi)
    auto mm = [&](const char* key, double& v, double lo, double hi) {
        if(const json* x = jget(*u, key); x && x->is_number()) v = std::clamp(x->get<double>(), lo, hi);
    };
    mm("touch_mm", l.touch_mm, 1, 50);
    mm("touch_text_mm", l.touch_text_mm, 1, 100);
    mm("gap_mm", l.gap_mm, 0, 50);
    mm("danger_mm", l.danger_mm, 0, 100);
    mm("font_mm", l.font_mm, 0.5, 50);
    mm("contrast", l.contrast, 1, 21);
    if(const json* s = jget(*u, "skip"); s && s->is_array())
        for(const json& r : *s) if(r.is_string()) l.skip.insert(r.get<std::string>());
    return l;
}

static std::string mm_text(double mm)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", mm);
    return b;
}

std::string UsabilityLimits::text() const
{
    return "dpi " + std::to_string(static_cast<int>(dpi)) + (dpi_set ? "" : " (assumed: set display.dpi to the panel's)") +
           ": press " + std::to_string(px(touch_mm)) + " x " + std::to_string(px(touch_text_mm)) + " px (" + mm_text(touch_mm) + " x " +
           mm_text(touch_text_mm) + " mm" + (gloves ? ", gloves" : "") + "), gap " + std::to_string(px(gap_mm)) + ", next to a dangerous action " +
           std::to_string(px(danger_mm)) + ", font " + std::to_string(px(font_mm)) + " px, contrast " + mm_text(contrast) + " : 1";
}

// ---------------------------------------------------------------- what the widgets are

namespace {

struct Rec {
    lv_obj_t* obj = nullptr;
    const BuiltWidget* b = nullptr;
    std::string type;
    lv_area_t box{};
};

bool contains_obj(lv_obj_t* outer, lv_obj_t* o)
{
    for(; o; o = lv_obj_get_parent(o)) if(o == outer) return true;
    return false;
}

const BuiltWidget* built_of(lv_obj_t* o)
{
    auto it = built_widgets().find(o);
    return it == built_widgets().end() ? nullptr : &it->second;
}

// The widget an object is part of (itself, or the nearest one it is in that was built from the JSON).
const BuiltWidget* owner_of(lv_obj_t* o, lv_obj_t** owner = nullptr)
{
    for(; o; o = lv_obj_get_parent(o))
        if(const BuiltWidget* b = built_of(o)) { if(owner) *owner = o; return b; }
    return nullptr;
}

std::string lower(std::string s)
{
    for(char& c : s) if(c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

bool skipped(const json& w, const char* rule)
{
    if(const json* u = jget(w, "usability"); u && u->is_object())
        if(const json* s = jget(*u, "skip"); s && s->is_array())
            for(const json& r : *s) if(r.is_string() && r.get<std::string>() == rule) return true;
    return false;
}

// "hidden": true / "disabled": true on the widget or on one it is in (a bind counts as shown, enabled).
bool hidden_in_json(lv_obj_t* o, const char* key)
{
    for(; o; o = lv_obj_get_parent(o))
        if(const BuiltWidget* b = built_of(o); b && jbool(b->w, key, false)) return true;
    return false;
}

const char* const kEvents[] = { "on_click", "on_press", "on_release", "on_long_press", "on_long_press_repeat" };

// The actions of an event: one object or a list.
std::vector<const json*> actions_of(const json& w, const char* ev)
{
    std::vector<const json*> out;
    const json* a = jget(w, ev);
    if(!a) return out;
    if(a->is_object()) out.push_back(a);
    else if(a->is_array()) for(const json& x : *a) if(x.is_object()) out.push_back(&x);
    return out;
}
bool has_event(const json& w, const char* ev) { return !actions_of(w, ev).empty(); }

bool pressable(const BuiltWidget& b, const std::string& type)
{
    static const std::set<std::string> kinds{ "button", "switch", "checkbox", "slider", "dropdown", "roller", "textarea", "datetime_input" };
    if(kinds.count(type)) return true;
    if(type == "arc") return jbool(b.w, "adjustable", false);
    if(type == "alarm_banner" && jbool(b.w, "ack_on_tap", false)) return true;
    if(type == "numeric_display" || type == "text_display") return jbool(b.w, "input", false);
    if(type == "password_display") return jbool(b.w, "input", true);
    for(const char* ev : kEvents) if(has_event(b.w, ev)) return true;
    return jbool(b.w, "clickable", false);
}

// A text of LV_SYMBOL_* only (the private use area) and spaces: no words.
bool symbols_only(const std::string& s)
{
    uint32_t i = 0;
    bool any = false;
    while(uint32_t c = lv_text_encoded_next(s.c_str(), &i)) {
        if(c == ' ') continue;
        if(c < 0xE000 || c > 0xF8FF) return false;
        any = true;
    }
    return any || s.empty();
}

// Every text the widget's "text" can be: in each language of the project ("@id"), or as it is.
std::vector<std::string> texts_of(const json& w)
{
    std::vector<std::string> out;
    const std::string t = jstr(w, "text", "");
    if(t.size() > 1 && t[0] == '@') {
        if(const json* tx = project().section("texts"))
            if(const json* e = jget(*tx, t.c_str() + 1); e && e->is_object())
                for(auto it = e->begin(); it != e->end(); ++it) if(it.value().is_string()) out.push_back(it.value().get<std::string>());
    }
    else if(!t.empty()) out.push_back(t);
    return out;
}

bool has_bind(const json& w, const char* key)
{
    const json* b = jget(w, "bind");
    return b && b->is_object() && jget(*b, key);
}

// ---- dangerous: the widget's own word, exit / restart, a word with an action that writes
bool writes(const json& w)
{
    for(const char* ev : kEvents)
        for(const json* a : actions_of(w, ev)) {
            const std::string n = jstr(*a, "action", "");
            if(n == "set" || n == "toggle" || n == "inc" || n == "dec" || n == "script" || n == "exit" || n == "restart") return true;
        }
    return false;
}
bool exits(const json& w)
{
    for(const char* ev : kEvents)
        for(const json* a : actions_of(w, ev)) {
            const std::string n = jstr(*a, "action", "");
            if(n == "exit" || n == "restart") return true;
        }
    return false;
}
bool danger_word(const std::string& text)
{
    static const char* const words[] = {
        "stop", "reset", "delete", "clear", "erase", "abort",
        "停止", "リセット", "削除", "消去",
        "zurücksetzen", "löschen",
        "复位", "删除", "清除" };
    const std::string t = lower(text);
    for(const char* w : words) if(t.find(w) != std::string::npos) return true;
    return false;
}
bool dangerous(lv_obj_t* obj, const BuiltWidget& b)
{
    if(const json* u = jget(b.w, "usability"); u && u->is_object())
        if(const json* d = jget(*u, "danger"); d && d->is_boolean()) return d->get<bool>();
    if(exits(b.w)) return true;
    if(!writes(b.w)) return false;
    for(const std::string& t : texts_of(b.w)) if(danger_word(t)) return true;
    // (a text in a label inside it)
    const uint32_t n = lv_obj_get_child_count(obj);
    for(uint32_t i = 0; i < n; i++)
        if(const BuiltWidget* c = built_of(lv_obj_get_child(obj, static_cast<int32_t>(i))))
            for(const std::string& t : texts_of(c->w)) if(danger_word(t)) return true;
    return false;
}
// A guard: a popup to confirm, or a long press only.
bool guarded(const json& w)
{
    for(const char* ev : kEvents)
        for(const json* a : actions_of(w, ev)) if(jstr(*a, "action", "") == "popup") return true;
    return has_event(w, "on_long_press") && !has_event(w, "on_click") && !has_event(w, "on_press") && !has_event(w, "on_release");
}

// ---- shown together? The "visible" / "hidden" binds of a widget and of what it is in.
struct Cond { const Tag* tag; Cmp cmp; double num; bool invert; };
std::vector<Cond> visible_conds(const Screen& scr, lv_obj_t* o)
{
    std::vector<Cond> out;
    for(const Binding* b : scr.bindings)
        if(b->kind == BindKind::Visible && b->tag && !b->cmp_tag && !b->cmp_is_str && contains_obj(b->obj, o))
            out.push_back({ b->tag, b->cmp, b->cmp_num, b->invert });
    return out;
}
bool holds(const Cond& c, double v)
{
    bool r = false;
    switch(c.cmp) {
        case Cmp::None: r = v != 0; break;
        case Cmp::Eq: r = v == c.num; break;
        case Cmp::Ne: r = v != c.num; break;
        case Cmp::Gt: r = v > c.num; break;
        case Cmp::Lt: r = v < c.num; break;
        case Cmp::Ge: r = v >= c.num; break;
        case Cmp::Le: r = v <= c.num; break;
    }
    return c.invert ? !r : r;
}
// Two widgets that one tag never shows at the same time (a Start and a Stop in one place).
bool never_together(const std::vector<Cond>& a, const std::vector<Cond>& b)
{
    for(const Cond& x : a)
        for(const Cond& y : b) {
            if(x.tag != y.tag) continue;
            std::vector<double> vs{ 0, 1, -1, 1e12, -1e12 };
            for(double n : { x.num, y.num }) { vs.push_back(n); vs.push_back(n - 1); vs.push_back(n + 1); vs.push_back(n - 0.5); vs.push_back(n + 0.5); }
            bool both = false;
            for(double v : vs) if(holds(x, v) && holds(y, v)) { both = true; break; }
            if(!both) return true;
        }
    return false;
}

// Two widgets that do the same when pressed (a picture and the one over it, both going to one screen): pressing the
// wrong one of them does no harm.
bool same_action(const BuiltWidget& a, const BuiltWidget& b)
{
    bool any = false;
    for(const char* ev : kEvents) {
        const bool ha = a.w.is_object() && a.w.contains(ev), hb = b.w.is_object() && b.w.contains(ev);
        if(ha != hb) return false;
        if(!ha) continue;
        if(a.w[ev] != b.w[ev]) return false;
        any = true;
    }
    return any;
}
bool covers(const lv_area_t& outer, const lv_area_t& in)
{
    return outer.x1 <= in.x1 && outer.y1 <= in.y1 && outer.x2 >= in.x2 && outer.y2 >= in.y2;
}

int gap(const lv_area_t& a, const lv_area_t& b)
{
    const int dx = std::max(0, std::max(a.x1, b.x1) - std::min(a.x2, b.x2) - 1);
    const int dy = std::max(0, std::max(a.y1, b.y1) - std::min(a.y2, b.y2) - 1);
    return std::max(dx, dy);
}
int width(const lv_area_t& a) { return a.x2 - a.x1 + 1; }
int height(const lv_area_t& a) { return a.y2 - a.y1 + 1; }
bool overlaps(const lv_area_t& a, const lv_area_t& b) { return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2; }

// The part two areas share; false: none
bool common(lv_area_t* out, const lv_area_t* a, const lv_area_t* b)
{
    *out = { std::max(a->x1, b->x1), std::max(a->y1, b->y1), std::min(a->x2, b->x2), std::min(a->y2, b->y2) };
    return out->x1 <= out->x2 && out->y1 <= out->y2;
}
// Where the letters of a label are drawn, a box for each line (not its box: a line of a large font has room above and
// below, and a title stands in it).
std::vector<lv_area_t> ink_of(lv_obj_t* label)
{
    std::vector<lv_area_t> out;
    const char* txt = lv_label_get_text(label);
    const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    lv_area_t box;
    lv_obj_get_content_coords(label, &box);
    int32_t line_y = INT32_MIN;
    uint32_t at = 0, i = 0;
    while(txt[at] && i < 2000) {
        const uint32_t c = lv_text_encoded_next(txt, &at);
        const uint32_t id = i++;
        lv_font_glyph_dsc_t g{};
        if(c <= ' ' || !lv_font_get_glyph_dsc(font, &g, c, 0) || g.box_w == 0 || g.box_h == 0) continue;
        lv_point_t p;
        lv_label_get_letter_pos(label, id, &p);
        const int32_t x = box.x1 + p.x + g.ofs_x, y = box.y1 + p.y + (font->line_height - font->base_line) - g.box_h - g.ofs_y;
        lv_area_t a{ x, y, x + g.box_w - 1, y + g.box_h - 1 };
        if(!common(&a, &a, &box)) continue;       // (cut there: not drawn)
        if(out.empty() || p.y != line_y) { out.push_back(a); line_y = p.y; }
        else { lv_area_t& l = out.back(); l = { std::min(l.x1, a.x1), std::min(l.y1, a.y1), std::max(l.x2, a.x2), std::max(l.y2, a.y2) }; }
    }
    return out;
}

std::string name_of(const Rec& r)
{
    const std::string n = jstr(r.b->w, "name", "");
    if(!n.empty()) return n;
    const std::vector<std::string> t = texts_of(r.b->w);
    const std::string text = t.empty() ? "" : project().section("texts") && jstr(r.b->w, "text", "").rfind('@', 0) == 0 ? texts().resolve(jstr(r.b->w, "text", "")) : t[0];
    if(!text.empty() && !symbols_only(text)) return "\"" + text + "\"";
    return r.b->path.empty() ? r.type : r.b->path;
}

std::string px_mm(int px, double dpi)
{
    return std::to_string(px) + " px (" + mm_text(px * 25.4 / dpi) + " mm)";
}

// ---- contrast
double channel(uint8_t v)
{
    const double c = v / 255.0;
    return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}
double luminance(lv_color_t c) { return 0.2126 * channel(c.red) + 0.7152 * channel(c.green) + 0.0722 * channel(c.blue); }
double ratio(lv_color_t a, lv_color_t b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
std::string hex(lv_color_t c)
{
    char b[8];
    std::snprintf(b, sizeof b, "#%02x%02x%02x", c.red, c.green, c.blue);
    return b;
}
bool shown(lv_obj_t* o)
{
    for(; o; o = lv_obj_get_parent(o)) if(lv_obj_is_hidden(o)) return false;
    return true;
}
int opa_of(lv_obj_t* o)
{
    int opa = 255;
    for(; o; o = lv_obj_get_parent(o)) opa = opa * lv_obj_get_style_opa(o, LV_PART_MAIN) / 255;
    return opa;
}
void in_draw_order(lv_obj_t* o, std::vector<lv_obj_t*>& out)
{
    out.push_back(o);
    const uint32_t n = lv_obj_get_child_count(o);
    for(uint32_t i = 0; i < n; i++) in_draw_order(lv_obj_get_child(o, static_cast<int32_t>(i)), out);
}
bool is_picture(lv_obj_t* o)
{
    return lv_obj_check_type(o, &lv_image_class) || lv_obj_check_type(o, &lv_canvas_class);
}
// Is the point outside something the object is in, that cuts off what lies outside it?
bool cut_off(lv_obj_t* o, const lv_point_t& p)
{
    for(lv_obj_t* in = lv_obj_get_parent(o); in; in = lv_obj_get_parent(in)) {
        if(lv_obj_is_overflow_visible(in)) continue;
        lv_area_t a;
        lv_obj_get_coords(in, &a);
        if(p.x < a.x1 || p.x > a.x2 || p.y < a.y1 || p.y > a.y2) return true;
    }
    return false;
}
// What is behind a point of the text, as drawn: the fills under it from the bottom up, each by its opacity. False: a
// picture or a gradient is there (not checked); why says which.
bool behind(lv_obj_t* root, lv_obj_t* text, lv_color_t& out, std::string& why)
{
    lv_area_t a;
    lv_obj_get_coords(text, &a);
    const lv_point_t p{ (a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2 };
    std::vector<lv_obj_t*> order;
    in_draw_order(root, order);
    lv_color_t c = lv_color_white();
    for(lv_obj_t* o : order) {
        if(o != text && contains_obj(text, o)) continue;              // (what is in the text: drawn over it)
        if(!shown(o)) continue;
        lv_area_t oa;
        lv_obj_get_coords(o, &oa);
        if(p.x < oa.x1 || p.x > oa.x2 || p.y < oa.y1 || p.y > oa.y2) continue;
        if(cut_off(o, p)) continue;                                   // (a row of a list scrolled out of sight)
        // (the backdrop of a popup: the screen under it is dimmed - the box's own fill is what counts)
        const int opa = lv_obj_get_style_bg_opa(o, LV_PART_MAIN) * opa_of(o) / 255;
        if(o != text && is_picture(o)) { why = "a picture"; return false; }
        if(lv_obj_get_style_bg_image_src(o, LV_PART_MAIN) && opa_of(o) > 0) { why = "a picture"; return false; }
        if(opa <= 0) { if(o == text) break; continue; }
        if(lv_obj_get_style_bg_grad_dir(o, LV_PART_MAIN) != LV_GRAD_DIR_NONE) { why = "a gradient"; return false; }
        const lv_color_t f = lv_obj_get_style_bg_color(o, LV_PART_MAIN);
        c = lv_color_mix(f, c, static_cast<lv_opa_t>(std::min(opa, 255)));
        if(o == text) break;
    }
    out = c;
    return true;
}

} // namespace

// ---------------------------------------------------------------- the pass

void UsabilityPass::start()
{
    built_widgets().clear();
    remember_built() = true;
}
void UsabilityPass::stop() { remember_built() = false; }

void UsabilityPass::add(UsabilityFinding f, const std::string& key)
{
    if(!said_.insert(key).second) return;
    found_.push_back(std::move(f));
}

void UsabilityPass::look(const std::string& screen, const std::string& file, const std::string& lang, bool texts_only)
{
    Ui::Impl& m = *ui().impl_;
    Screen* scr = m.find_screen(screen);
    if(!scr || !scr->obj) return;
    lv_obj_t* root = scr->obj;
    lv_obj_update_layout(scr->popup ? lv_layer_top() : root);        // (flex, "content", percentages: final)
    const std::string tmpl = jstr(scr->source, "template", "");

    // every widget built from the JSON on it, in draw order
    std::vector<lv_obj_t*> order;
    in_draw_order(root, order);
    std::vector<Rec> recs;
    for(lv_obj_t* o : order)
        if(const BuiltWidget* b = built_of(o)) {
            Rec r{ o, b, lower(jstr(b->w, "type", "panel")), {} };
            lv_obj_get_coords(o, &r.box);
            recs.push_back(r);
        }
    auto finding = [&](const Rec& r, const char* rule) {
        UsabilityFinding f;
        f.screen = screen;
        f.file = file;
        f.path = r.b->path;
        f.tmpl = r.b->from_template ? tmpl : "";
        f.widget = name_of(r);
        f.kind = r.type;
        f.rule = rule;
        f.box = r.box;
        return f;
    };
    auto key = [&](const Rec& r, const char* rule) { return screen + "|" + r.b->path + "|" + (r.b->from_template ? "t" : "") + "|" + rule; };
    auto rule_on = [&](const Rec& r, const char* rule) { return !lim_.skip.count(rule) && !skipped(r.b->w, rule); };
    const double dpi = lim_.dpi;

    if(!texts_only) {
        // ---- pressable widgets: small, close, danger
        std::vector<const Rec*> press;
        for(const Rec& r : recs)
            if(pressable(*r.b, r.type) && !hidden_in_json(r.obj, "hidden") && !hidden_in_json(r.obj, "disabled") && width(r.box) > 1 && height(r.box) > 1)
                press.push_back(&r);
        for(const Rec* r : press) {
            if(r->b->from_template || !rule_on(*r, "small")) continue;
            const int w = width(r->box), h = height(r->box);
            static const std::set<std::string> short_side{ "switch", "checkbox", "slider", "arc", "roller" };
            std::string text;
            if(short_side.count(r->type)) {
                const int need = lim_.px(lim_.touch_mm);
                int side = std::min(w, h);
                const char* around = "";
                // (a slider is taken around its bar too, up to a finger's width: not outside its panel, nor on a widget beside it)
                if(r->type == "slider" && side < lim_.px(kFingerMm)) {
                    const bool upright = w < h;
                    int before = (lim_.px(kFingerMm) - side + 1) / 2, after = before;
                    const lv_area_t& a = r->box;
                    for(lv_obj_t* p = lv_obj_get_parent(r->obj); p; p = lv_obj_get_parent(p)) {
                        lv_area_t c;
                        lv_obj_get_coords(p, &c);
                        before = std::min<int>(before, upright ? a.x1 - c.x1 : a.y1 - c.y1);
                        after = std::min<int>(after, upright ? c.x2 - a.x2 : c.y2 - a.y2);
                    }
                    for(const Rec* o : press) {
                        const lv_area_t& c = o->box;
                        if(o == r || contains_obj(o->obj, r->obj) || covers(c, a)) continue;
                        if(upright ? c.y2 < a.y1 || c.y1 > a.y2 : c.x2 < a.x1 || c.x1 > a.x2) continue;
                        const int up = (upright ? a.x1 - c.x2 : a.y1 - c.y2) - 1, down = (upright ? c.x1 - a.x2 : c.y1 - a.y2) - 1;
                        const int part = o->type == "slider" ? 2 : 1;                 // (between two sliders: half each)
                        if(up >= 0) before = std::min(before, up / part);
                        if(down >= 0) after = std::min(after, down / part);
                    }
                    side += std::max(0, before) + std::max(0, after);
                    around = " with the space around it";
                }
                if(side < need)
                    text = px_mm(side, dpi) + (w < h ? " wide" : " high") + around + " - " + px_mm(need, dpi) + " to press with a finger";
            }
            else {
                // with a text (a word), or a symbol / a picture only
                bool words = r->type == "label" || r->type == "dropdown" || r->type == "textarea" || r->type == "datetime_input" ||
                             r->type == "numeric_display" || r->type == "text_display" || r->type == "password_display" || has_bind(r->b->w, "text");
                for(const std::string& t : texts_of(r->b->w)) if(!symbols_only(t)) words = true;
                for(const Rec& c : recs)
                    if(c.obj != r->obj && contains_obj(r->obj, c.obj) && (c.type == "label" || c.type == "button"))
                        for(const std::string& t : texts_of(c.b->w)) if(!symbols_only(t)) words = true;
                const int need_h = lim_.px(lim_.touch_mm), need_w = lim_.px(words ? lim_.touch_text_mm : lim_.touch_mm);
                if(h < need_h) text = px_mm(h, dpi) + " high - " + px_mm(need_h, dpi) + " to press with a finger";
                if(w < need_w) text += (text.empty() ? "" : "; ") + px_mm(w, dpi) + " wide - " + px_mm(need_w, dpi) +
                                       (words ? " for a widget with a text" : "");
            }
            if(!text.empty()) { UsabilityFinding f = finding(*r, "small"); f.text = text; add(std::move(f), key(*r, "small")); }
        }
        std::map<const Rec*, std::vector<Cond>> conds;
        for(const Rec* r : press) conds[r] = visible_conds(*scr, r->obj);
        std::map<const Rec*, bool> danger;
        for(const Rec* r : press) danger[r] = dangerous(r->obj, *r->b) && !guarded(r->b->w);
        for(size_t i = 0; i < press.size(); i++)
            for(size_t j = i + 1; j < press.size(); j++) {
                const Rec* a = press[i];
                const Rec* b = press[j];
                if(a->b->from_template && b->b->from_template) continue;     // (the template's own screen says it)
                if(contains_obj(a->obj, b->obj) || contains_obj(b->obj, a->obj)) continue;
                if(never_together(conds[a], conds[b])) continue;
                if(same_action(*a->b, *b->b)) continue;
                // a layer shown by a bind over the whole of the other (a "tap anywhere to stop the demo"): while it is
                // shown it is meant to take every press
                if((covers(a->box, b->box) && !conds[a].empty()) || (covers(b->box, a->box) && !conds[b].empty())) continue;
                const int g = gap(a->box, b->box);
                // the dangerous one is said (the one of this screen when the other comes from the template)
                const Rec* d = danger[a] && !a->b->from_template ? a : danger[b] && !b->b->from_template ? b : nullptr;
                const int need_d = lim_.px(lim_.danger_mm), need_g = lim_.px(lim_.gap_mm);
                if(d && g < need_d && rule_on(*d, "danger")) {
                    const Rec* o = d == a ? b : a;
                    UsabilityFinding f = finding(*d, "danger");
                    f.danger = true;
                    f.text = px_mm(g, dpi) + " from " + name_of(*o) + " - " + px_mm(need_d, dpi) + " next to an action that stops, resets or deletes";
                    f.has_other = true;
                    f.other_path = o->b->path;
                    f.other_widget = name_of(*o);
                    f.other_tmpl = o->b->from_template ? tmpl : "";
                    f.other_box = o->box;
                    add(std::move(f), key(*d, "danger") + "|" + o->b->path);
                    continue;
                }
                if(g < need_g) {
                    const Rec* s = a->b->from_template ? b : a;              // (said on the widget of this screen)
                    const Rec* o = s == a ? b : a;
                    if(!rule_on(*s, "close")) continue;
                    UsabilityFinding f = finding(*s, "close");
                    f.text = (g == 0 ? std::string("on top of ") : px_mm(g, dpi) + " from ") + name_of(*o) + " - " + px_mm(need_g, dpi) + " between two widgets to press";
                    f.has_other = true;
                    f.other_path = o->b->path;
                    f.other_widget = name_of(*o);
                    f.other_tmpl = o->b->from_template ? tmpl : "";
                    f.other_box = o->box;
                    add(std::move(f), key(*s, "close") + "|" + o->b->path);
                }
            }

        // ---- colour alone: a colour that follows a tag, nothing near it that shows the tag otherwise
        for(const Binding* b : scr->bindings) {
            const bool colour = b->kind == BindKind::BgColor || b->kind == BindKind::TextColor || b->kind == BindKind::BorderColor ||
                                b->kind == BindKind::ImageRecolor || b->kind == BindKind::Fill || b->kind == BindKind::Stroke ||
                                (b->kind == BindKind::Checked && b->wk == Widget::Led);
            if(!colour || !b->tag) continue;
            lv_obj_t* wobj = nullptr;
            const BuiltWidget* wb = owner_of(b->obj, &wobj);
            if(!wb || wb->from_template) continue;
            const Rec* r = nullptr;
            for(const Rec& x : recs) if(x.obj == wobj) r = &x;
            if(!r || !rule_on(*r, "colour") || r->type == "alarm_banner" || r->type == "alarm_list") continue;
            const int near = lim_.px(2.0);
            bool told = false;
            for(const Binding* o : scr->bindings) {
                if(o->tag != b->tag) continue;
                const bool other = o->kind == BindKind::Text || o->kind == BindKind::Visible || o->kind == BindKind::Value ||
                                   (o->kind == BindKind::Checked && o->wk != Widget::Led) || o->kind == BindKind::X || o->kind == BindKind::Y ||
                                   o->kind == BindKind::Rotation || o->kind == BindKind::Anim;
                if(!other) continue;
                if(contains_obj(wobj, o->obj) || contains_obj(o->obj, wobj)) { told = true; break; }
                lv_area_t oa;
                lv_obj_get_coords(o->obj, &oa);
                if(overlaps(oa, r->box)) { told = true; break; }
                if(lv_obj_get_parent(o->obj) == lv_obj_get_parent(wobj) && gap(oa, r->box) <= near) { told = true; break; }
                lv_obj_t* oo = nullptr;
                owner_of(o->obj, &oo);
                if(oo && lv_obj_get_parent(oo) == lv_obj_get_parent(wobj) && gap(oa, r->box) <= near) { told = true; break; }
            }
            if(told) continue;
            UsabilityFinding f = finding(*r, "colour");
            f.text = "only its colour follows \"" + b->tag->name() + "\" - add a text or a symbol that changes with it";
            add(std::move(f), key(*r, "colour"));
        }
    }

    // ---- ... and a list of alarms of more than one severity without the word for it: critical and warning are red and amber
    if(!texts_only && alarms().severities().size() > 1)
        for(const Rec& r : recs) {
            if(r.type != "alarm_list" || r.b->from_template || !rule_on(r, "colour") || !jstr(r.b->w, "severity", "").empty()) continue;
            const json* cols = jget(r.b->w, "columns");
            if(cols && cols->is_array() && std::find(cols->begin(), cols->end(), json("severity")) != cols->end()) continue;
            UsabilityFinding f = finding(r, "colour");
            f.text = "how severe an alarm is shows only in the colour of its row - add \"severity\" to \"columns\"";
            add(std::move(f), key(r, "colour"));
        }

    // ---- a text drawn over another text, now or when a bind shows it ("Bottom end" over the position it speaks of)
    {
        struct Ink { size_t at; Rec r; lv_obj_t* o; std::vector<Cond> conds; bool now; std::vector<lv_area_t> lines; };
        std::vector<Ink> inks;
        for(size_t at = 0; at < order.size(); at++) {
            lv_obj_t* o = order[at];
            if(!lv_obj_check_type(o, &lv_label_class) || hidden_in_json(o, "hidden") || opa_of(o) == 0) continue;
            lv_obj_t* wobj = nullptr;
            const BuiltWidget* wb = owner_of(o, &wobj);
            if(!wb || (wobj != o && (lv_obj_get_parent(o) != wobj || lower(jstr(wb->w, "type", "panel")) != "button"))) continue;
            Ink k{ at, Rec{ wobj, wb, lower(jstr(wb->w, "type", "panel")), {} }, o, visible_conds(*scr, o), shown(o), {} };
            if(!k.now && k.conds.empty()) continue;                       // (hidden by something else: when it shows is not known)
            // (hidden in a flex or a grid: it has no place before it is shown)
            bool placed = true;
            for(lv_obj_t* p = o; p && lv_obj_get_parent(p); p = lv_obj_get_parent(p))
                if(lv_obj_is_hidden(p) && lv_obj_get_style_layout(lv_obj_get_parent(p), LV_PART_MAIN) != LV_LAYOUT_NONE) placed = false;
            if(!placed) continue;
            lv_obj_get_coords(wobj, &k.r.box);
            k.lines = ink_of(o);
            if(!k.lines.empty()) inks.push_back(std::move(k));
        }
        for(size_t j = 1; j < inks.size(); j++)
            for(size_t i = 0; i < j; i++) {
                const Ink& a = inks[i];
                const Ink& b = inks[j];
                if(a.r.b->from_template && b.r.b->from_template) continue;
                // both are there now, or one always is and a bind shows the other (two binds: whether they ever meet is not known)
                if(!(a.now && b.now) && !(a.now && a.conds.empty()) && !(b.now && b.conds.empty())) continue;
                if(never_together(a.conds, b.conds)) continue;
                lv_area_t both{};
                bool over = false;
                for(const lv_area_t& x : a.lines) for(const lv_area_t& y : b.lines)
                    if(!over && common(&both, &x, &y) && width(both) > 1 && height(both) > 1) over = true;
                if(!over) continue;
                // what is drawn between them and covers the place (the panel the upper text stands on): the lower is not seen
                bool covered = false;
                for(size_t at = a.at + 1; at <= b.at && !covered; at++) {
                    lv_obj_t* o = order[at];
                    lv_area_t c;
                    lv_obj_get_coords(o, &c);
                    covered = !contains_obj(o, a.o) && lv_obj_get_style_bg_opa(o, LV_PART_MAIN) > LV_OPA_50 && overlaps(c, both);
                }
                if(covered) continue;
                const Ink& own = b.r.b->from_template || (b.conds.empty() && !a.conds.empty() && !a.r.b->from_template) ? a : b;   // (said at the one that comes and goes)
                const Ink& other = &own == &a ? b : a;
                if(!rule_on(own.r, "text") || !rule_on(other.r, "text")) continue;
                UsabilityFinding f = finding(own.r, "text");
                f.text = "drawn over the text \"" + std::string(lv_label_get_text(other.o)) + "\" (" + other.r.b->path + ") - move one of them";
                add(std::move(f), key(own.r, "text") + "|over|" + other.r.b->path);
            }
    }

    // ---- texts: the labels of the JSON and the text of a button (contrast, font, fit)
    for(lv_obj_t* o : order) {
        if(!lv_obj_check_type(o, &lv_label_class) || !shown(o)) continue;
        lv_obj_t* wobj = nullptr;
        const BuiltWidget* wb = owner_of(o, &wobj);
        if(!wb || wb->from_template) continue;
        if(wobj != o && lv_obj_get_parent(o) != wobj) continue;           // (a label deep in a widget's own parts)
        const std::string wtype = lower(jstr(wb->w, "type", "panel"));
        if(wobj != o && wtype != "button") continue;
        if(hidden_in_json(o, "hidden")) continue;
        const char* txt = lv_label_get_text(o);
        if(!txt || !*txt || symbols_only(txt)) continue;
        Rec r{ wobj, wb, wtype, {} };
        lv_obj_get_coords(wobj, &r.box);
        const lv_font_t* font = lv_obj_get_style_text_font(o, LV_PART_MAIN);
        const int size = font_size_of(font);
        if(!texts_only && size > 0 && size < lim_.px(lim_.font_mm) && rule_on(r, "text")) {
            UsabilityFinding f = finding(r, "text");
            f.text = "font " + px_mm(size, dpi) + " - " + px_mm(lim_.px(lim_.font_mm), dpi) + " or more";
            add(std::move(f), key(r, "text") + "|font");
        }
        // -- contrast (the first language only: the colours are the same in all)
        if(!texts_only && rule_on(r, "contrast") && !hidden_in_json(o, "disabled")) {
            const double want = size >= 24 ? std::min(3.0, lim_.contrast) : lim_.contrast;
            // (a widget greyed by a bind now - every tag is 0 in a check - is read as it is when enabled)
            std::vector<lv_obj_t*> undone;
            for(lv_obj_t* p = o; p; p = lv_obj_get_parent(p))
                if(lv_obj_has_state(p, LV_STATE_DISABLED)) { lv_obj_remove_state(p, LV_STATE_DISABLED); undone.push_back(p); }
            // As it is now, checked, and at each value of a tag that colours it: the text, its widget and what they are in
            // take the colours of that value together, as on the device. (The text's colour alone was tried on the
            // background of another value - a wrong warning -, and a panel around it was not tried at all.)
            struct Variant { std::string when; Tag* tag = nullptr; double num = 0; lv_state_t state = LV_STATE_DEFAULT; };
            std::vector<Variant> vs(1);
            if(jbool(wb->w, "checkable", false) || wtype == "switch") vs.push_back({ " (checked)", nullptr, 0, LV_STATE_CHECKED });
            std::vector<Binding*> colours;
            for(Binding* b : scr->bindings)
                if(b->tag && !b->color_map.empty() && ((b->kind == BindKind::TextColor && (b->obj == o || b->obj == wobj)) ||
                                                       (b->kind == BindKind::BgColor && contains_obj(b->obj, o)))) colours.push_back(b);
            const std::vector<Cond> seen_when = visible_conds(*scr, o);
            for(const Binding* b : colours)
                for(const auto& m : b->color_map.by_number) {
                    const double n = m.first;
                    if(std::any_of(vs.begin(), vs.end(), [&](const Variant& v) { return v.tag == b->tag && v.num == n; })) continue;
                    if(std::any_of(seen_when.begin(), seen_when.end(), [&](const Cond& c) { return c.tag == b->tag && !holds(c, n); })) continue;
                    char nb[32];
                    std::snprintf(nb, sizeof nb, "%g", n);
                    vs.push_back({ " (when \"" + b->tag->name() + "\" is " + nb + ")", b->tag, n });
                }
            auto colour_as = [&](const Tag* tag, const Value& value) { for(Binding* b : colours) if(b->tag == tag) b->on_tag_changed(value, nullptr); };
            for(const Variant& v : vs) {
                if(v.state) lv_obj_add_state(wobj, v.state);
                if(v.tag) colour_as(v.tag, Value::number(v.num, v.tag->type()));
                lv_color_t bg{};
                std::string why;
                const bool ok = behind(root, o, bg, why);
                const lv_color_t tc = lv_obj_get_style_text_color(o, LV_PART_MAIN);
                const int topa = lv_obj_get_style_text_opa(o, LV_PART_MAIN) * opa_of(o) / 255;
                if(v.state) lv_obj_remove_state(wobj, v.state);
                if(v.tag) colour_as(v.tag, v.tag->get());         // (what it shows now, again)
                if(!ok) {
                    UsabilityFinding f = finding(r, "contrast");
                    f.checked = false;
                    f.text = "contrast not checked: " + why + " behind the text";
                    add(std::move(f), key(r, "contrast") + "|not");
                    break;
                }
                const lv_color_t drawn = topa < 255 ? lv_color_mix(tc, bg, static_cast<lv_opa_t>(std::max(0, topa))) : tc;
                const double q = ratio(drawn, bg);
                if(q + 1e-9 < want) {
                    char b[24];
                    std::snprintf(b, sizeof b, "%.1f", q);
                    UsabilityFinding f = finding(r, "contrast");
                    f.text = "contrast " + std::string(b) + " : 1 (" + hex(drawn) + " on " + hex(bg) + ")" + v.when + " - " + mm_text(want) + " or more";
                    add(std::move(f), key(r, "contrast"));
                    break;
                }
            }
            for(lv_obj_t* p : undone) lv_obj_add_state(p, LV_STATE_DISABLED);
        }
        // -- fit, in this language: the text as shown, and the values a bound text can show
        if(!rule_on(r, "text")) continue;
        std::vector<std::pair<Binding*, std::vector<Value>>> samples;
        std::vector<Binding*> open_ended;                    // numbers whose tag has no min / max
        for(Binding* b : scr->bindings) {
            if(b->kind != BindKind::Text || b->obj != o || !b->tag) continue;
            std::vector<Value> vals;
            double lo = 0, hi = 0;
            const TagType t = b->tag->type();
            if(!b->text_map.empty()) {
                for(const auto& [n, s] : b->text_map.by_number) vals.push_back(Value::number(n, t == TagType::Int ? TagType::Int : TagType::Float));
            }
            else if(t == TagType::Int || t == TagType::Float) {
                if(b->tag->limits(lo, hi)) { vals.push_back(Value::number(lo, t)); vals.push_back(Value::number(hi, t)); }
                // (without limits nothing is assumed: six digits made 128 finds on one demo project of 3-digit fields.
                // Where it would be cut goes into one line under the findings; the project cannot set limits on sys.*)
                else if(b->tag->name().rfind("sys.", 0) != 0) open_ended.push_back(b);
            }
            else if(t == TagType::Bool) { vals.push_back(Value::number(0, TagType::Bool)); vals.push_back(Value::number(1, TagType::Bool)); }
            if(!vals.empty()) samples.emplace_back(b, vals);
        }
        auto fits = [&](std::string& say) {
            lv_obj_update_layout(scr->popup ? lv_layer_top() : root);
            const char* s = lv_label_get_text(o);
            if(!s || !*s) return true;
            const int32_t letter = lv_obj_get_style_text_letter_space(o, LV_PART_MAIN), line = lv_obj_get_style_text_line_space(o, LV_PART_MAIN);
            lv_area_t la;
            lv_obj_get_coords(o, &la);
            const lv_label_long_mode_t mode = lv_label_get_long_mode(o);
            const bool scrolls = mode == LV_LABEL_LONG_MODE_SCROLL || mode == LV_LABEL_LONG_MODE_SCROLL_CIRCULAR;
            const int32_t cw = lv_obj_get_content_width(o), ch = lv_obj_get_content_height(o);
            // (a line a few px higher than its box is drawn whole - the line height has room above and below the
            // letters: only half a line or more is a cut)
            const int32_t half_line = lv_font_get_line_height(font) / 2;
            lv_point_t one;
            lv_text_get_size(&one, s, font, letter, line, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if(!scrolls && mode != LV_LABEL_LONG_MODE_WRAP && one.x > cw + 1) {
                say = "\"" + std::string(s) + "\" needs " + std::to_string(one.x) + " px, it has " + std::to_string(cw);
                return false;
            }
            if(mode == LV_LABEL_LONG_MODE_WRAP && lv_obj_get_style_height(o, LV_PART_MAIN) != LV_SIZE_CONTENT) {
                lv_point_t wrapped;
                lv_text_get_size(&wrapped, s, font, letter, line, cw, LV_TEXT_FLAG_NONE);
                if(wrapped.y > ch + half_line) {
                    say = "\"" + std::string(s) + "\" needs " + std::to_string(wrapped.y) + " px high, it has " + std::to_string(ch);
                    return false;
                }
            }
            // what it is in cuts it (a label of its own size in a button, a panel)
            for(lv_obj_t* p = lv_obj_get_parent(o); p && p != lv_layer_top(); p = lv_obj_get_parent(p)) {
                if(lv_obj_is_overflow_visible(p)) continue;
                if(lv_obj_is_scrollable(p) && p != wobj && built_of(p) && jbool(built_of(p)->w, "scrollable", false)) break;
                lv_area_t pa;
                lv_obj_get_coords(p, &pa);
                const bool across = la.x1 < pa.x1 - 1 || la.x2 > pa.x2 + 1, down = la.y1 < pa.y1 - half_line || la.y2 > pa.y2 + half_line;
                if(across || down) {
                    say = "\"" + std::string(s) + "\" needs " + std::to_string(width(la)) + " px, the " + (p == wobj ? wtype : std::string("widget it is in")) +
                          " has " + std::to_string(width(pa));
                    if(!across) say = "\"" + std::string(s) + "\" needs " + std::to_string(height(la)) + " px high, it has " + std::to_string(height(pa));
                    return false;
                }
                if(p == root) break;
            }
            return true;
        };
        std::string say;
        bool cut = !fits(say);
        if(!cut)
            for(auto& [b, vals] : samples) {
                for(const Value& v : vals) {
                    b->on_tag_changed(v, nullptr);
                    if(!fits(say)) { cut = true; break; }
                }
                b->on_tag_changed(b->tag->get(), nullptr);
                if(cut) break;
            }
        if(!cut)
            for(Binding* b : open_ended) {
                std::string ignored;
                for(double v = 9; v < 1e6; v = v * 10 + 9) {
                    b->on_tag_changed(Value::number(v, b->tag->type()), nullptr);
                    if(fits(ignored)) continue;
                    const auto it = unbounded_.emplace(b->tag->name(), v).first;
                    it->second = std::min(it->second, v);
                    break;
                }
                b->on_tag_changed(b->tag->get(), nullptr);
            }
        if(!samples.empty() || !open_ended.empty()) lv_obj_update_layout(scr->popup ? lv_layer_top() : root);
        if(cut) {
            UsabilityFinding f = finding(r, "text");
            f.lang = lang;
            f.text = "cut" + (lang.empty() ? std::string() : " in " + lang) + ": " + say;
            add(std::move(f), key(r, "text") + "|" + lang);
        }
    }
}

std::vector<UsabilityFinding> UsabilityPass::findings() const
{
    std::vector<UsabilityFinding> out = found_;
    std::stable_sort(out.begin(), out.end(), [](const UsabilityFinding& a, const UsabilityFinding& b) {
        if(a.danger != b.danger) return a.danger;
        if(a.file != b.file) return a.file < b.file;
        if(a.tmpl != b.tmpl) return a.tmpl < b.tmpl;
        return a.path < b.path;
    });
    // (one widget's findings together: a stable sort by place keeps them in the order they were found)
    return out;
}

std::vector<std::string> usability_lines(const UsabilityPass& pass)
{
    std::vector<std::string> out;
    const std::vector<UsabilityFinding> fs = pass.findings();
    out.push_back("usability (" + std::to_string(fs.size()) + " found; " + pass.limits().text() + "):");
    std::string last;
    for(const UsabilityFinding& f : fs) {
        const std::string head = "  " + f.file + ": " + (f.widget == f.path ? f.kind + " " + f.path : f.widget + " (" + f.kind + (f.path.empty() ? "" : ", " + f.path) + ")") +
                                 (f.tmpl.empty() ? "" : " in template \"" + f.tmpl + "\"");
        if(head != last) { out.push_back(head + ":"); last = head; }
        out.push_back("    - " + f.text);
    }
    if(!pass.unbounded().empty()) {
        std::string l = "  numbers without \"min\" / \"max\" on their tag, looked at with the value they have; cut at: ";
        std::vector<std::pair<std::string, double>> soonest(pass.unbounded().begin(), pass.unbounded().end());
        std::stable_sort(soonest.begin(), soonest.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        constexpr size_t kNamed = 8;                         // (a screen of a hundred numbers: the JSON has them all)
        for(size_t i = 0; i < soonest.size() && i < kNamed; i++)
            l += (i ? ", " : "") + soonest[i].first + " " + std::to_string(static_cast<int>(soonest[i].second));
        if(soonest.size() > kNamed) l += " and " + std::to_string(soonest.size() - kNamed) + " more";
        out.push_back(l);
    }
    return out;
}

json usability_json(const UsabilityPass& pass)
{
    json items = json::array();
    auto box = [](const lv_area_t& a) { return json::array({ a.x1, a.y1, width(a), height(a) }); };
    for(const UsabilityFinding& f : pass.findings()) {
        json j{ { "screen", f.screen }, { "file", f.file }, { "path", f.path }, { "template", f.tmpl.empty() ? json() : json(f.tmpl) },
                { "widget", f.widget }, { "type", f.kind }, { "rule", f.rule }, { "lang", f.lang.empty() ? json() : json(f.lang) },
                { "text", f.text }, { "box", box(f.box) }, { "checked", f.checked } };
        if(f.has_other) j["other"] = json{ { "path", f.other_path }, { "widget", f.other_widget }, { "template", f.other_tmpl.empty() ? json() : json(f.other_tmpl) }, { "box", box(f.other_box) } };
        items.push_back(std::move(j));
    }
    json open = json::array();
    for(const auto& [tag, v] : pass.unbounded()) open.push_back(json{ { "tag", tag }, { "cut_at", static_cast<int>(v) } });
    const UsabilityLimits& l = pass.limits();
    return json{ { "limits", { { "dpi", l.dpi }, { "dpi_set", l.dpi_set }, { "touch_px", l.px(l.touch_mm) }, { "touch_text_px", l.px(l.touch_text_mm) },
                               { "gap_px", l.px(l.gap_mm) }, { "danger_px", l.px(l.danger_mm) }, { "font_px", l.px(l.font_mm) }, { "contrast", l.contrast } } },
                 { "items", items }, { "unbounded", open } };
}

} // namespace hml
