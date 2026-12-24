// UI loader: the Ui class - the screens of a project (registered, built when first shown, on templates), which one
// is shown, popups, the navigation history - and what the rest of the runtime asks of it (ui.hpp).
// Its other parts are in ui_*.cpp: see ui_internal.hpp.
#include "ui_internal.hpp"
#include "src/misc/cache/instance/lv_image_cache.h"

namespace hml {

namespace {
constexpr size_t kHistoryLen = 16;

} // namespace

// ---------------------------------------------------------------- screens

// The screen at `idx` becomes the one on the display: bring its widgets up to date with the
// tags that changed while it was not shown.
void Ui::Impl::set_shown(int idx)
{
    for(auto& sc : screens) if(!sc->popup) sc->shown = false;     // (open popups stay shown)
    if(idx < 0 || static_cast<size_t>(idx) >= screens.size()) { s_some_screen_shown = false; return; }
    Screen& scr = *screens[static_cast<size_t>(idx)];
    scr.shown = true;
    s_some_screen_shown = true;
    if(!scr.popup) {
        if(Tag* t = screen_tag(); t && t->get().format() != scr.name) {
            t->set_string(scr.name, nullptr);
            // the new screen shows its own name at once (not one frame later, at the dispatch)
            for(Binding* b : scr.bindings) if(b->tag == t) b->on_tag_changed(t->get(), nullptr);
        }
    }
    bring_up_to_date(scr);
    badge_hold_sync();                                            // (a keyboard left open on the screen that was left holds nothing)
    update_anims();                                               // (those of the screen that was left stop)
}

bool Ui::Impl::open_popup(const std::string& name)
{
    Screen* scr = find_screen(name);
    if(!scr) { HML_WARN("popup: unknown screen '%s'", name.c_str()); return false; }
    if(!scr->popup) { HML_WARN("popup: screen '%s' is not a popup (\"popup\": true)", name.c_str()); return false; }
    if(!users().allowed(scr->level)) { users().request_login(scr->level); return false; }   // (the popup is not opened)
    ensure_built(*scr);
    int idx = 0;
    while(screens[static_cast<size_t>(idx)].get() != scr) idx++;
    popups.erase(std::remove(popups.begin(), popups.end(), idx), popups.end());     // open already: to the top
    popups.push_back(idx);
    lv_obj_set_hidden(scr->backdrop, false);
    lv_obj_move_foreground(scr->backdrop);
    const bool was = scr->shown;
    scr->shown = true;
    bring_up_to_date(*scr);
    badge_hold_sync();                                            // (a keyboard left open in the popup holds again)
    update_anims();
    if(!was) scripts().on_screen(name, true);
    return true;
}

bool Ui::Impl::close_popup(const std::string& name)
{
    if(popups.empty()) return false;
    int idx = popups.back();
    if(!name.empty()) {
        Screen* scr = find_screen(name);
        auto it = std::find_if(popups.begin(), popups.end(), [&](int i) { return screens[static_cast<size_t>(i)].get() == scr; });
        if(it == popups.end()) return false;
        idx = *it;
    }
    popups.erase(std::remove(popups.begin(), popups.end(), idx), popups.end());
    Screen& scr = *screens[static_cast<size_t>(idx)];
    lv_obj_set_hidden(scr.backdrop, true);
    scr.shown = false;
    badge_hold_sync();                                            // (its keyboard may still be open: it holds nothing now)
    update_anims();
    scripts().on_screen(scr.name, false);
    return true;
}

// Before going to <target>: a change to another screen that was asked for in this same pass has not begun yet - the
// target is still the active screen, LVGL took the change to it for done and drew the other one, while the runtime was
// on the target (a screen_show script that goes back at once). It begins now, so that the way back is a change too.
static void begin_pending_change(lv_obj_t* target)
{
    lv_obj_t* loading = lv_display_get_screen_loading(lv_obj_get_display(target));
    if(loading && loading != target && lv_screen_active() == target) lv_anim_refr_now();
}

bool Ui::Impl::show_screen(const std::string& name, const std::string& anim, bool replace)
{
    Screen* scr = find_screen(name);
    if(!scr) { HML_WARN("goto: unknown screen '%s'", name.c_str()); return false; }
    if(scr->popup) return open_popup(name);                  // (a goto to a popup opens it)
    int idx = 0;
    while(screens[static_cast<size_t>(idx)].get() != scr) idx++;
    if(idx == current) return true;
    if(!users().allowed(scr->level)) {                       // log in first, then continue to it
        users().request_login(scr->level, name, anim);
        return false;
    }
    ensure_built(*scr);
    close_all_popups();                                      // a popup belongs to the screen it was opened on

    lv_obj_t* prev = lv_screen_active();
    bool prev_is_ours = false;
    for(const auto& s : screens) if(s->obj == prev) prev_is_ours = true;

    std::string left;
    if(current >= 0) {
        if(!replace) {
            if(history.size() == kHistoryLen) history.pop_front();
            history.push_back(current);
        }
        left = screens[static_cast<size_t>(current)]->name;
    }
    current = idx;
    // a page of the system settings opens at its top (it kept where it was scrolled to: the first
    // switch of the Deploy page and the filter of the Tags page were out of sight)
    if(name.rfind("__system_", 0) == 0)
        for(uint32_t i = 0; i < lv_obj_get_child_count(scr->obj); i++) lv_obj_scroll_to_y(lv_obj_get_child(scr->obj, static_cast<int32_t>(i)), 0, LV_ANIM_OFF);
    set_shown(idx);                                          // before it is drawn
    bool animated = !anim.empty() && !iequals(anim, "none");
    // The previous screen is deleted only when it is not one of ours (the blank screen from unload_all).
    begin_pending_change(scr->obj);
    lv_screen_load_anim(scr->obj, parse_anim(anim), animated ? 250 : 0, 0, !prev_is_ours);
    // screen_hide / screen_show scripts; they may navigate again, so nothing of ours is touched after this
    std::string shown = name;
    if(!left.empty()) scripts().on_screen(left, false);
    scripts().on_screen(shown, true);
    return true;
}

// ================================================================ Ui

Ui::Ui() : impl_(std::make_unique<Impl>()) {}
Ui::~Ui() = default;

void Ui::init(lv_indev_t* keyboard_indev, AppCallbacks cb)
{
    Impl& m = *impl_;
    m.app = std::move(cb);
    m.kb_indev = keyboard_indev;
    if(!m.group) {
        lv_style_init(&m.style_disabled);
        lv_style_set_opa(&m.style_disabled, LV_OPA_40);
        m.disabled_ready = true;
        set_light_theme(s_kb_light);
        m.group = lv_group_create();
        lv_timer_create([](lv_timer_t*) { ui().impl_->check_held(); }, 20, nullptr);      // (ui_internal.hpp: Held)
        lv_group_set_default(m.group);
        if(m.kb_indev) lv_indev_set_group(m.kb_indev, m.group);
    }
}

// What cannot be pressed is faded. On a dark screen that is enough: light text on a dimmed
// colour. On a light one the same fading left white text on a pale colour - nothing to read:
// there the text is dark, and it is faded a little less.
void Ui::set_light_theme(bool light)
{
    Impl& m = *impl_;
    if(!m.disabled_ready) return;                    // (set again when the style is made)
    lv_style_set_opa(&m.style_disabled, static_cast<lv_opa_t>(light ? LV_OPA_60 : LV_OPA_40));
    if(light) lv_style_set_text_color(&m.style_disabled, lv_color_hex(0x16202b));
    else lv_style_remove_prop(&m.style_disabled, LV_STYLE_TEXT_COLOR);
    lv_obj_report_style_change(&m.style_disabled);
}

// Every kind of binding (review 4 SAF14: only text / value / checked were - a lamp made with bind.bg_color, a colour
// map, "visible" or an animation "when" stayed bright on the old value). A widget is greyed when any of its bindings
// - or the tag a condition compares with - is stale.
void Ui::flash(const std::string& text, uint32_t ms)
{
    static lv_obj_t* s_band = nullptr;
    static lv_timer_t* s_band_timer = nullptr;
    if(s_band_timer) { lv_timer_delete(s_band_timer); s_band_timer = nullptr; }
    if(s_band && lv_obj_is_valid(s_band)) lv_obj_delete(s_band);
    s_band = nullptr;
    if(text.empty() || !lv_is_initialized()) return;
    s_band = lv_label_create(lv_layer_top());
    lv_label_set_text(s_band, text.c_str());
    lv_label_set_long_mode(s_band, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(s_band, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(s_band, lv_pct(90), LV_PART_MAIN);
    lv_obj_set_clickable(s_band, false);
    lv_obj_set_style_bg_opa(s_band, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_band, lv_color_hex(0x37474F), LV_PART_MAIN);
    lv_obj_set_style_text_color(s_band, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(s_band, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(s_band, 8, LV_PART_MAIN);
    lv_obj_set_style_radius(s_band, 6, LV_PART_MAIN);
    lv_obj_align(s_band, LV_ALIGN_TOP_MID, 0, 8);
    s_band_timer = lv_timer_create([](lv_timer_t*) {
        s_band_timer = nullptr;
        if(s_band && lv_obj_is_valid(s_band)) lv_obj_delete(s_band);
        s_band = nullptr;
    }, ms, nullptr);
    lv_timer_set_repeat_count(s_band_timer, 1);
}

void Ui::show_stale(const std::function<bool(const Tag&)>& offline)
{
    for(auto& scr : impl_->screens) {
        if(!scr->obj) continue;
        std::map<lv_obj_t*, bool> off;                    // widget -> one of its bindings is stale
        for(Binding* b : scr->bindings) {
            if(!b->obj || !b->tag || !binding_shows_stale(*b)) continue;
            const bool stale = (b->tag->follows_device() && offline(*b->tag)) || (b->cmp_tag && b->cmp_tag->follows_device() && offline(*b->cmp_tag));
            auto it = off.emplace(stale_widget(b->obj), stale).first;          // (a button's text: the button)
            it->second = it->second || stale;
        }
        // the widgets that read their tags themselves (a trend, a table, a date / time input ...: ui_shows_tags) -
        // they stayed bright on old values (review 4, SAF14)
        for(const auto& [obj, shown] : scr->own_tags) {
            bool stale = false;
            for(const Tag* t : shown) if(offline(*t)) { stale = true; break; }
            auto it = off.emplace(obj, stale).first;
            it->second = it->second || stale;
        }
        bool changed = false;
        for(const auto& [obj, stale] : off) changed = set_stale(obj, stale) || changed;
        // their texts stay readable (ui_binding.cpp): looked at again when something changed - a stale widget may lie in
        // another - and now and then on the screen that is shown, for what a stale widget built since (rows, a list)
        const bool again = scr->obj == lv_screen_active() && ++scr->stale_looks % 2 == 0;
        if(changed || again)
            for(const auto& [obj, stale] : off) if(stale) stale_readable(obj, changed);
    }
}

void ui_shows_tags(lv_obj_t* widget, const std::vector<Tag*>& shown)
{
    Screen* scr = ui().impl_->building;
    if(!widget || !scr) return;
    std::vector<Tag*> device;
    for(Tag* t : shown) if(t && t->follows_device() && std::find(device.begin(), device.end(), t) == device.end()) device.push_back(t);
    if(device.empty()) return;
    if(scr->stale_objs.insert(widget).second) add_stale_styles(widget);
    scr->own_tags.emplace_back(widget, std::move(device));
}

void ui_shows_tags(lv_obj_t* widget, const std::vector<std::string>& tag_names)
{
    std::vector<Tag*> shown;
    for(const std::string& n : tag_names) shown.push_back(tags().find(n));
    ui_shows_tags(widget, shown);
}

void Ui::register_action(const std::string& name, std::function<void(const std::string& arg)> fn)
{
    impl_->named_actions[name] = std::move(fn);
}

std::vector<std::string> Ui::action_names() const
{
    std::vector<std::string> out;
    for(const auto& a : impl_->named_actions) out.push_back(a.first);
    return out;
}

int Ui::run_actions(const json& actions)
{
    ActionList list;
    if(actions.is_array()) { for(const json& j : actions) if(j.is_object()) if(auto a = impl_->parse_action(j)) list.actions.push_back(std::move(*a)); }
    else if(actions.is_object()) { if(auto a = impl_->parse_action(actions)) list.actions.push_back(std::move(*a)); }
    const bool was = impl_->system_touch, was_login = impl_->login_touch;   // (a schedule, a scan: nobody touched a system screen for these)
    impl_->system_touch = impl_->login_touch = false;
    impl_->detached++;
    impl_->run_actions(list);
    impl_->detached--;
    impl_->system_touch = was;
    impl_->login_touch = was_login;
    return static_cast<int>(list.actions.size());
}

bool Ui::touched_on_system_screen() const { return impl_->system_touch; }

void Ui::widget_writes(lv_obj_t* obj, const std::function<void()>& write)
{
    const bool was = impl_->system_touch;
    impl_->system_touch = false;
    const lv_obj_t* root = obj ? lv_obj_get_screen(obj) : nullptr;
    for(const auto& s : impl_->screens)
        if(root && s->obj == root && !s->popup) impl_->system_touch = s->name.rfind("__system", 0) == 0;
    write();
    impl_->system_touch = was;
}
bool Ui::touched_by_person() const { return impl_->person_touch; }
bool Ui::login_keys_allowed() const { return impl_->login_touch || (!impl_->person_touch && impl_->detached == 0); }

bool Ui::call_action_from_script(const std::string& name, const std::string& arg)
{
    const bool was = impl_->system_touch, was_login = impl_->login_touch;
    impl_->system_touch = impl_->login_touch = false;
    impl_->detached++;
    const bool r = call_action(name, arg);
    impl_->detached--;
    impl_->system_touch = was;
    impl_->login_touch = was_login;
    return r;
}

bool Ui::call_action(const std::string& name, const std::string& arg)
{
    auto it = impl_->named_actions.find(name);
    if(it == impl_->named_actions.end()) return false;
    it->second(arg);
    return true;
}

bool Ui::add_screen(const json& screen, const std::string& base_dir)
{
    Impl& m = *impl_;
    if(!screen.is_object()) return false;
    Impl::screen_tag();
    auto name = jstr_opt(screen, "name");
    if(!name) { HML_WARN("screen without \"name\" skipped"); return false; }
    if(m.find_screen(*name)) { HML_WARN("screen '%s' defined twice", name->c_str()); return false; }
    // (building, laying out and drawing widgets calls itself once per level: 2000 levels ended the runtime)
    if(children_deeper_than(screen)) { HML_ERROR("screen '%s' is not built: its widgets are nested deeper than %d levels (\"children\")", name->c_str(), kMaxWidgetDepth); return false; }
    if(count_widgets(screen, kMaxScreenWidgets) > kMaxScreenWidgets) {
        HML_ERROR("screen '%s' is not built: it has more than %d widgets", name->c_str(), static_cast<int>(kMaxScreenWidgets));
        return false;
    }
    auto scr = std::make_unique<Screen>();
    scr->name = *name;
    scr->level = std::max(0, static_cast<int>(jnum(screen, "level", 0)));
    scr->popup = jbool(screen, "popup", false);
    scr->def = screen;
    scr->source = screen;
    scr->base_dir = base_dir;
    m.screens.push_back(std::move(scr));
    return true;
}

std::vector<std::string> Ui::drop_overfull_screens()
{
    Impl& m = *impl_;
    // first all of them are counted, then taken out: a screen on a template that is itself too big with ITS template is
    // counted with the whole chain, as `--check` counts it (taken out one by one, the second lost its template and was
    // built without it)
    std::vector<std::string> dropped;
    for(const auto& s : m.screens) {
        const Screen& scr = *s;
        if(scr.obj || !jhas(scr.source, "template")) continue;
        size_t n = count_widgets(scr.source, kMaxScreenWidgets);
        for(const json& layer : m.template_layers(scr, scr.source, true)) n += count_widgets(layer, kMaxScreenWidgets);
        if(n <= kMaxScreenWidgets) continue;
        HML_ERROR("screen '%s' is not built: with the widgets of its template '%s' it has more than %d widgets", scr.name.c_str(),
                  jstr(scr.source, "template", "").c_str(), static_cast<int>(kMaxScreenWidgets));
        dropped.push_back(scr.name);
    }
    for(const std::string& name : dropped)
        m.screens.erase(std::remove_if(m.screens.begin(), m.screens.end(), [&](const std::unique_ptr<Screen>& s) { return s->name == name; }), m.screens.end());
    return dropped;
}

// "${name}" in the texts of a template -> what the screen that uses it gives ("template_args"),
// "${screen}" -> the name of that screen. What nobody gives is empty.
json template_fill(const json& j, const std::map<std::string, std::string>& args)
{
    if(j.is_string()) {
        const std::string& s = j.get_ref<const std::string&>();
        if(s.find("${") == std::string::npos) return j;
        std::string out;
        for(size_t i = 0; i < s.size();) {
            const size_t a = s.find("${", i);
            if(a == std::string::npos) { out += s.substr(i); break; }
            const size_t b = s.find('}', a + 2);
            if(b == std::string::npos) { out += s.substr(i); break; }
            out += s.substr(i, a - i);
            auto it = args.find(s.substr(a + 2, b - a - 2));
            if(it != args.end()) out += it->second;
            i = b + 1;
        }
        return out;
    }
    if(j.is_array()) { json out = json::array(); for(const json& x : j) out.push_back(template_fill(x, args)); return out; }
    if(j.is_object()) { json out = json::object(); for(auto it = j.begin(); it != j.end(); ++it) out[it.key()] = template_fill(it.value(), args); return out; }
    return j;
}

// The screens a screen is built on, the outermost first: its "template", the template of that ...
// A template that is not there, is a popup, or leads back to a screen already taken ends the chain.
std::vector<json> Ui::Impl::template_layers(const Screen& scr, const json& def, bool quiet)
{
    std::vector<json> out;
    std::vector<std::string> seen{ scr.name };
    std::string next = jstr(def, "template", "");
    while(!next.empty()) {
        Screen* t = find_screen(next);
        if(!t) { if(!quiet) HML_WARN("screen '%s': unknown template '%s'", scr.name.c_str(), next.c_str()); break; }
        if(std::find(seen.begin(), seen.end(), next) != seen.end()) { if(!quiet) HML_WARN("screen '%s': the templates form a ring (at '%s')", scr.name.c_str(), next.c_str()); break; }
        if(t->popup) { if(!quiet) HML_WARN("screen '%s': the template '%s' is a popup", scr.name.c_str(), next.c_str()); break; }
        if(seen.size() > 8) { if(!quiet) HML_WARN("screen '%s': more than 8 templates on top of each other", scr.name.c_str()); break; }
        seen.push_back(next);
        out.insert(out.begin(), t->source);
        next = jstr(t->source, "template", "");
    }
    return out;
}

// The widgets of a screen that was just built get their sizes and places here, before the screen is on the display
// - not at its first frame. LVGL looks at the scrollbars of the parent for every child it gives a size or a place
// (lv_obj_refr_size / lv_obj_move_to -> lv_obj_scrollbar_invalidate), and how far a parent scrolls is found by going
// through all of its children: a panel with 10 000 widgets went through 10 000 x 10 000 (issue 424: half of the
// 4.6 s such a screen took on a PC; a Raspberry Pi 4 needed 50 s). Nothing of the screen is drawn yet, so there is
// no scrollbar to redraw: the parents with many children have theirs switched off for this one layout.
namespace {
constexpr uint32_t kManyChildren = 32;

void first_layout(lv_obj_t* root)
{
    std::vector<std::pair<lv_obj_t*, lv_scrollbar_mode_t>> held;
    std::vector<lv_obj_t*> todo{ root };
    while(!todo.empty()) {
        lv_obj_t* o = todo.back();
        todo.pop_back();
        const uint32_t n = lv_obj_get_child_count(o);
        if(n >= kManyChildren && lv_obj_get_scrollbar_mode(o) != LV_SCROLLBAR_MODE_OFF) {
            held.emplace_back(o, lv_obj_get_scrollbar_mode(o));
            lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
        }
        for(uint32_t i = 0; i < n; i++) todo.push_back(lv_obj_get_child(o, static_cast<int32_t>(i)));
    }
    lv_obj_update_layout(root);
    for(const auto& [o, mode] : held) lv_obj_set_scrollbar_mode(o, mode);
}
} // namespace

void Ui::Impl::ensure_built(Screen& scr)
{
    if(scr.obj) return;
    Screen* outer = building;                                // (a screen is not built from within another, but be safe)
    const std::string outer_dir = base_dir;
    const json def = std::move(scr.def);
    scr.def = json();
    base_dir = scr.base_dir;
    s_image_base_dir = base_dir;
    if(scr.popup) {
        // the backdrop: dims the screen (unless "dim": false) and takes every touch (modal)
        scr.backdrop = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(scr.backdrop);
        lv_obj_set_size(scr.backdrop, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(scr.backdrop, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(scr.backdrop, static_cast<lv_opa_t>(jbool(def, "dim", true) ? LV_OPA_50 : LV_OPA_TRANSP), 0);
        lv_obj_set_clickable(scr.backdrop, true);
        lv_obj_set_hidden(scr.backdrop, true);
        keyboard_outside_press(scr.backdrop, &scr);          // (beside the box while its keyboard is open: closes it, #385)
        scr.obj = lv_obj_create(scr.backdrop);
        lv_obj_set_size(scr.obj, lv_pct(60), lv_pct(60));
        lv_obj_center(scr.obj);
        json box = def;
        box.erase("children");
        box.erase("hidden");
        apply_common(scr.obj, box);                          // w / h / x / y / align / style
    }
    else scr.obj = lv_obj_create(nullptr);
    building = &scr;

    // "template": the look and the widgets of another screen come first (a header, a navigation
    // that is the same everywhere), what this screen has itself goes on top
    if(jhas(def, "template")) {
        std::map<std::string, std::string> args{ { "screen", scr.name } };
        if(const json* a = jget(def, "template_args"); a && a->is_object())
            for(auto it = a->begin(); it != a->end(); ++it) {
                if(it.value().is_string()) args[it.key()] = it.value().get<std::string>();
                else if(it.value().is_number() || it.value().is_boolean()) args[it.key()] = it.value().dump();
            }
        for(const json& layer : template_layers(scr, def)) {
            if(!scr.popup) {
                apply_layout(scr.obj, layer);
                apply_styles(scr.obj, layer);
                if(jhas(layer, "scrollable") && !jbool(layer, "scrollable", true)) lv_obj_set_scrollable(scr.obj, false);
            }
            json filled = json::object();
            if(const json* ch = jget(layer, "children")) filled["children"] = template_fill(*ch, args);
            building_template() = true;
            build_children(scr.obj, filled);
            building_template() = false;
        }
    }
    if(!scr.popup) {
        apply_layout(scr.obj, def);
        apply_styles(scr.obj, def);
    }
    if(jhas(def, "scrollable") && !jbool(def, "scrollable", true)) lv_obj_set_scrollable(scr.obj, false);
    build_children(scr.obj, def);
    // A field to type into and no keyboard: the screen gets the one the designer's palette places (at the bottom, the
    // whole width). The manual says a keyboard comes up when a field is pressed; without one a press only selected
    // the text, and nothing - not the designer, not --check - said that a keyboard was missing.
    // (not in a popup: its box is 60 % of the display by default, a keyboard 45 % of it had keys of 12 px - a popup
    // with a field still puts a keyboard of its own in it)
    if(scr.has_input && !scr.keyboard && !scr.popup)
        build_widget(scr.obj, json{ { "type", "keyboard" }, { "align", "bottom_mid" }, { "w", "100%" }, { "h", "45%" } });
    first_layout(scr.obj);

    building = outer;
    base_dir = outer_dir;
    s_image_base_dir = base_dir;
}

lv_obj_t* Ui::build_screen(const json& screen, const std::string& base_dir)
{
    if(!add_screen(screen, base_dir)) return nullptr;
    Screen& scr = *impl_->screens.back();
    impl_->ensure_built(scr);
    return scr.obj;
}

size_t Ui::build_pending(size_t max)
{
    size_t left = 0;
    for(auto& s : impl_->screens) {
        if(s->obj) continue;
        if(max > 0) { impl_->ensure_built(*s); max--; }
        else left++;
    }
    return left;
}

bool Ui::replace_source(const json& screen)
{
    auto name = jstr_opt(screen, "name");
    if(!name) return false;
    for(auto& s : impl_->screens) if(s->name == *name) { s->source = screen; return true; }
    return false;
}

void Ui::rebuild_all()
{
    std::vector<std::pair<json, std::string>> defs;
    for(auto& s : impl_->screens) defs.emplace_back(s->source, s->base_dir);
    unload_all();
    for(auto& [def, dir] : defs) add_screen(def, dir);
}

void Ui::request_restart(RestartTarget what)
{
    if(impl_->app.request_restart) impl_->app.request_restart(what);
}

int Ui::release_held(const char* why) { return impl_->release_all(why); }

void Ui::unload_all()
{
    Impl& m = *impl_;
    m.release_all("the screens are closed");                  // (before the widgets go: a reload)
    hide_note();                                              // (a note belongs to a field of these screens)
    tags().unsubscribe_group(SubGroup::UI);
    for(auto& c : m.charts) if(c->timer) lv_timer_delete(c->timer);
    m.charts.clear();
    for(auto& a : m.anims) lv_anim_delete(a.get(), nullptr);   // before their widgets go
    m.anims.clear();

    // LVGL needs an active screen at all times: load a blank one, then delete ours.
    // The blank screen is deleted automatically when the next screen is loaded (see show_screen).
    lv_obj_t* blank = lv_obj_create(nullptr);
    lv_screen_load(blank);
    for(auto& s : m.screens) {
        if(s->backdrop) lv_obj_delete(s->backdrop);          // (a popup's box goes with it)
        else if(s->obj) lv_obj_delete(s->obj);
    }
    m.screens.clear();
    m.popups.clear();
    lv_image_cache_drop(nullptr);                            // (the files may have changed: read them again)
    s_some_screen_shown = false;
    m.bindings.clear();
    m.action_lists.clear();
    m.access_rules.clear();
    m.owned_strings.clear();
    m.current = -1;
    m.history.clear();
    fonts_release_unused();                                  // (the fonts of a file before that only these screens used)
}

bool Ui::show_screen(const std::string& name, const std::string& anim, bool replace)
{
    return impl_->show_screen(name, anim, replace);
}

void Ui::clear_history() { impl_->history.clear(); }

int Ui::screen_level(const std::string& name) const
{
    const Screen* s = impl_->find_screen(name);
    return s ? s->level : 0;
}

bool Ui::operable(lv_obj_t* obj, bool ask_login)
{
    for(lv_obj_t* o = obj; o; o = lv_obj_get_parent(o)) {
        const AccessRule* r = impl_->rule_of(o);
        if(!r || users().allowed(r->level)) continue;
        if(ask_login && r->deny == AccessRule::Deny::Login) users().request_login(r->level);
        return false;
    }
    return true;
}

void Ui::refresh_access()
{
    for(const auto& r : impl_->access_rules) impl_->apply_access(*r);
}

bool Ui::back()
{
    Impl& m = *impl_;
    // screens the current user may not see (any more) are skipped
    while(!m.history.empty()) {
        int top = m.history.back();
        if(top >= 0 && static_cast<size_t>(top) < m.screens.size() && users().allowed(m.screens[static_cast<size_t>(top)]->level)) break;
        m.history.pop_back();
    }
    if(!m.popups.empty()) { m.close_popup(""); return true; }   // "back" in a popup closes it
    if(m.history.empty()) return false;
    int idx = m.history.back();
    m.history.pop_back();
    if(idx < 0 || static_cast<size_t>(idx) >= m.screens.size()) return false;
    std::string left = m.current >= 0 ? m.screens[static_cast<size_t>(m.current)]->name : std::string();
    std::string shown = m.screens[static_cast<size_t>(idx)]->name;
    m.current = idx;
    m.ensure_built(*m.screens[static_cast<size_t>(idx)]);
    m.set_shown(idx);
    begin_pending_change(m.screens[static_cast<size_t>(idx)]->obj);
    lv_screen_load_anim(m.screens[static_cast<size_t>(idx)]->obj, LV_SCREEN_LOAD_ANIM_MOVE_RIGHT, 250, 0, false);
    if(!left.empty()) scripts().on_screen(left, false);
    scripts().on_screen(shown, true);
    return true;
}

bool Ui::open_popup(const std::string& name) { return impl_->open_popup(name); }
bool Ui::close_popup(const std::string& name) { return impl_->close_popup(name); }
std::vector<std::string> Ui::open_popups() const
{
    std::vector<std::string> out;
    for(int i : impl_->popups) out.push_back(impl_->screens[static_cast<size_t>(i)]->name);
    return out;
}

std::optional<std::string> Ui::current_screen() const
{
    const Impl& m = *impl_;
    if(m.current < 0) return std::nullopt;
    return m.screens[static_cast<size_t>(m.current)]->name;
}

std::vector<lv_obj_t*> Ui::named_widgets(const std::string& name) const
{
    const Impl& m = *impl_;
    std::vector<lv_obj_t*> roots;
    if(m.current >= 0 && m.screens[static_cast<size_t>(m.current)]->obj) roots.push_back(m.screens[static_cast<size_t>(m.current)]->obj);
    for(int i : m.popups) if(lv_obj_t* b = m.screens[static_cast<size_t>(i)]->backdrop) roots.push_back(b);
    std::vector<lv_obj_t*> out;
    for(const auto& [obj, n] : widget_names()) {
        if(n != name) continue;
        bool shown = true, inside = false;
        for(lv_obj_t* p = obj; p && shown; p = lv_obj_get_parent(p)) {
            if(lv_obj_is_hidden(p)) shown = false;
            if(std::find(roots.begin(), roots.end(), p) != roots.end()) { inside = true; break; }
        }
        if(shown && inside) out.push_back(obj);
    }
    return out;
}

std::string Ui::widget_name(lv_obj_t* obj) const
{
    auto it = widget_names().find(obj);
    return it == widget_names().end() ? std::string() : it->second;
}

bool Ui::has_screen(const std::string& name, bool* popup) const
{
    const Screen* s = impl_->find_screen(name);
    if(s && popup) *popup = s->popup;
    return s != nullptr;
}

size_t Ui::screen_count() const
{
    return impl_->screens.size();
}

std::vector<std::string> Ui::history() const
{
    std::vector<std::string> out;
    for(int idx : impl_->history) {
        if(idx >= 0 && static_cast<size_t>(idx) < impl_->screens.size()) out.push_back(impl_->screens[static_cast<size_t>(idx)]->name);
    }
    return out;
}

void Ui::set_history(const std::vector<std::string>& names)
{
    Impl& m = *impl_;
    m.history.clear();
    for(const std::string& n : names) {
        for(size_t i = 0; i < m.screens.size(); i++) {
            if(m.screens[i]->name == n) {
                if(m.history.size() == kHistoryLen) m.history.pop_front();
                m.history.push_back(static_cast<int>(i));
                break;
            }
        }
    }
}

Ui& ui()
{
    static Ui instance;
    return instance;
}

} // namespace hml
