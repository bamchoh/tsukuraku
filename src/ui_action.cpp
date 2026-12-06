// UI loader, actions: what "on_click" and its like do (goto, popup, set, toggle, call, script ...), read from a
// screen file and run; and "level" - who may operate a widget, and what the others get.
// (The parts of the UI loader: see ui_internal.hpp.)
#include "ui_internal.hpp"
#include "driver.hpp"

namespace hml {

// ---------------------------------------------------------------- actions

void Ui::Impl::run_actions(const ActionList& list, bool only_writes)
{
    // (actions are never the runtime's own writes - also when a page's command started them: a schedule run from its page)
    TagGuardSuspend not_the_runtime;
    OperationLog& oplog = operation_log();
    for(const Action& a : list.actions) {
        if(only_writes && a.kind != ActionKind::Set && a.kind != ActionKind::Toggle && a.kind != ActionKind::Inc && a.kind != ActionKind::Dec
           && a.kind != ActionKind::Script) continue;
        switch(a.kind) {
            case ActionKind::Goto:   oplog.record("screen", a.screen); show_screen(a.screen, a.anim); break;
            case ActionKind::Back:   oplog.record("screen", "(back)"); ui().back(); break;
            case ActionKind::Popup:
                // (a tag of a device that is away is not written, as "set" is not: the tag showed the value as if the
                // PLC had it - review 5, SAF8)
                for(const auto& [t, v] : a.sets) if(!write_refused_offline(*t)) t->set(v, nullptr);
                if(open_popup(a.screen)) oplog.record("screen", "popup " + a.screen);
                break;
            case ActionKind::Close:  close_popup(a.screen); break;
            case ActionKind::Set:
            case ActionKind::Toggle:
            case ActionKind::Inc:
            case ActionKind::Dec: {
                if(hml_runtime_owned_tag(a.tag->name())) { HML_WARN("%s: '%s' is reported by the runtime; it is not written", a.kind == ActionKind::Set ? "set" : "action", a.tag->name().c_str()); break; }
                // No connection to the tag's device: the write would not be sent. The tag keeps its value - it showed the
                // new one, as if the PLC had it - and the screen says so (write_watch.cpp). Not the OFF of a held button:
                // the driver keeps that one and sends it first when the connection is back.
                if(!list.release && tag_device_offline(*a.tag)) {
                    HML_WARN("action: '%s' is not written: no connection to '%s'", a.tag->name().c_str(), a.tag->device_driver().c_str());
                    write_notice_post(a.tag->device_driver(), a.tag->name(), WriteProblem::NotConnected);
                    oplog.record("write", a.tag->name(), a.tag->get().format(), "(not written: no connection)");
                    for(Held& h : held)
                        if(h.obj == acting_obj && std::find(h.written.begin(), h.written.end(), a.tag) == h.written.end()
                           && std::find(h.unwritten.begin(), h.unwritten.end(), a.tag) == h.unwritten.end()) h.unwritten.push_back(a.tag);
                    break;
                }
                // the release of a press that was refused for this tag, and the device is still away: there is no ON
                // in the PLC to take back, and nothing is kept for the reconnect (Held)
                if(list.release && release_skip && std::find(release_skip->begin(), release_skip->end(), a.tag) != release_skip->end()
                   && tag_device_offline(*a.tag)) {
                    HML_INFO("action: '%s' is not written at the release: the press was not written either (no connection to '%s')",
                             a.tag->name().c_str(), a.tag->device_driver().c_str());
                    break;
                }
                if(!list.release)
                    for(Held& h : held) {
                        if(h.obj != acting_obj) continue;
                        h.unwritten.erase(std::remove(h.unwritten.begin(), h.unwritten.end(), a.tag), h.unwritten.end());
                        if(std::find(h.written.begin(), h.written.end(), a.tag) == h.written.end()) h.written.push_back(a.tag);
                    }
                // ... and the device is back: written, but as any other value - nothing is kept or asked again for a
                // press that never went out (the stale OFF, sent later, switched off what somebody else had set)
                std::optional<MustArrivePause> ordinary;
                if(list.release && release_skip && std::find(release_skip->begin(), release_skip->end(), a.tag) != release_skip->end()) ordinary.emplace();
                const Value before = a.tag->get();
                if(a.kind == ActionKind::Set) a.tag->set(a.value, nullptr);
                else if(a.kind == ActionKind::Toggle) a.tag->set_number(a.tag->get_number() != 0 ? 0 : 1, nullptr);
                else a.tag->set_number(a.tag->get_number() + (a.kind == ActionKind::Inc ? a.by : -a.by), nullptr);
                if(oplog.enabled()) {
                    const Value after = a.tag->get();
                    if(before.num != after.num || before.str != after.str) oplog.record("write", a.tag->name(), before.format(), after.format());
                }
                break;
            }
            case ActionKind::Reload: oplog.record("system", "reload"); if(app.request_reload) app.request_reload(); break;
            case ActionKind::Exit:   oplog.record("system", "exit"); if(app.request_exit) app.request_exit(); break;
            case ActionKind::Restart: oplog.record("system", "restart"); if(app.request_restart) app.request_restart(a.restart); break;
            case ActionKind::Call: {
                // not the login screen's keys (they would spell the PIN); users.cpp records logins itself
                if(a.fn.rfind("user.", 0) != 0) oplog.record("call", a.fn, "", a.arg);
                auto it = named_actions.find(a.fn);
                if(it == named_actions.end()) HML_WARN("call: unknown action '%s'", a.fn.c_str());
                else it->second(a.arg);
                break;
            }
            case ActionKind::Script:
                oplog.record("script", a.fn.empty() ? "(inline)" : a.fn);
                if(!a.fn.empty()) scripts().run(a.fn);
                else scripts().exec(a.arg, "action");
                break;
        }
    }
}

void Ui::Impl::on_action_event(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_current_target_obj(e);
    const ActionList& list = *static_cast<ActionList*>(lv_event_get_user_data(e));
    Impl& m = *ui().impl_;
    std::optional<MustArrive> must;
    std::vector<Tag*> unwritten;
    if(list.release) {
        // the release of a press that was taken: it runs whoever is logged in by now
        auto h = std::find_if(m.held.begin(), m.held.end(), [&](const Held& x) { return x.obj == obj && x.list == &list; });
        // what it writes must reach the device (tag.hpp) - when there was a press: one that the level refused wrote
        // nothing, and its release (somebody logged in meanwhile) has nothing to take back
        if(h != m.held.end()) { unwritten = std::move(h->unwritten); m.held.erase(h); must.emplace(); }
        else if(list.forced || m.denied(obj)) return;       // (it ran already when the widget was taken away)
    }
    else if(m.denied(obj)) return;
    const bool was = m.system_touch, was_person = m.person_touch, was_login = m.login_touch;
    lv_obj_t* was_obj = m.acting_obj;
    const std::vector<Tag*>* was_skip = m.release_skip;
    m.system_touch = list.system_screen;
    m.login_touch = list.login_screen;
    m.person_touch = true;
    m.acting_obj = list.release ? nullptr : obj;
    m.release_skip = list.release ? &unwritten : nullptr;
    m.run_actions(list);
    m.system_touch = was;
    m.person_touch = was_person;
    m.login_touch = was_login;
    m.acting_obj = was_obj;
    m.release_skip = was_skip;
}

// ---------------------------------------------------------------- held widgets (see Held)

void Ui::Impl::on_held_event(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_current_target_obj(e);
    ActionList* list = static_cast<ActionList*>(lv_event_get_user_data(e));
    Impl& m = *ui().impl_;
    const auto h = std::find_if(m.held.begin(), m.held.end(), [&](const Held& x) { return x.obj == obj && x.list == list; });
    const lv_event_code_t code = lv_event_get_code(e);
    if(code == LV_EVENT_PRESSED) {
        if(m.denied(obj)) return;
        list->forced = false;
        if(h == m.held.end()) m.held.push_back({ obj, list, {}, {} });
        return;
    }
    if(h == m.held.end()) return;
    // PRESS_LOST: the press was taken from the widget (the finger slid to another one, something asked LVGL to wait
    // for the release): no RELEASED follows. DELETE: the widget goes.
    m.force_release(static_cast<size_t>(h - m.held.begin()), code == LV_EVENT_DELETE ? "it was deleted" : "the press was taken from it");
}

void Ui::Impl::force_release(size_t i, const char* why)
{
    const Held h = held[i];
    held.erase(held.begin() + static_cast<std::ptrdiff_t>(i));
    h.list->forced = true;
    HML_WARN("a widget was pressed and %s: its on_release runs now", why);
    MustArrive must;
    const bool was = system_touch, was_person = person_touch, was_login = login_touch;
    lv_obj_t* was_obj = acting_obj;
    const std::vector<Tag*>* was_skip = release_skip;
    system_touch = h.list->system_screen;
    login_touch = h.list->login_screen;
    person_touch = true;
    acting_obj = nullptr;
    release_skip = &h.unwritten;
    run_actions(*h.list, true);
    system_touch = was;
    person_touch = was_person;
    login_touch = was_login;
    acting_obj = was_obj;
    release_skip = was_skip;
}

int Ui::Impl::release_all(const char* why)
{
    int n = 0;
    while(!held.empty()) { force_release(held.size() - 1, why); n++; }
    return n;
}

void Ui::Impl::check_held()
{
    for(size_t i = held.size(); i-- > 0;) {
        if(i >= held.size()) continue;                       // (a release may run a script that releases others)
        lv_obj_t* obj = held[i].obj;
        const char* why = nullptr;
        if(!lv_obj_is_valid(obj)) why = "it was deleted";
        else if(lv_obj_has_state(obj, LV_STATE_DISABLED)) why = "it was disabled";
        else {
            for(lv_obj_t* p = obj; p && !why; p = lv_obj_get_parent(p)) if(lv_obj_is_hidden(p)) why = "it was hidden";
            lv_display_t* d = lv_obj_get_display(obj);
            lv_obj_t* scr = lv_obj_get_screen(obj);
            if(!why && d && scr != lv_display_get_screen_active(d) && scr != lv_display_get_layer_top(d) && scr != lv_display_get_layer_sys(d)
               && scr != lv_display_get_layer_bottom(d)) why = "its screen was left";
        }
        if(why) force_release(i, why);
    }
}

// Before the widget itself sees the press: a user who may not operate it gets no click, no
// drag, no edit; with "level_deny": "login" the login screen opens.
void Ui::Impl::on_access_press(lv_event_t* e)
{
    const AccessRule* r = static_cast<const AccessRule*>(lv_event_get_user_data(e));
    if(users().allowed(r->level)) return;
    if(lv_indev_t* indev = lv_indev_active()) lv_indev_wait_release(indev);
    lv_event_stop_processing(e);
    if(r->deny == AccessRule::Deny::Login) users().request_login(r->level);
}

void Ui::Impl::parse_access(lv_obj_t* obj, const json& w)
{
    int level = static_cast<int>(jnum(w, "level", 0));
    if(level <= 0) return;
    auto r = std::make_unique<AccessRule>();
    r->obj = obj;
    r->level = level;
    std::string deny = jstr(w, "level_deny", "disable");
    if(iequals(deny, "hide")) r->deny = AccessRule::Deny::Hide;
    else if(iequals(deny, "login")) r->deny = AccessRule::Deny::Login;
    else if(!iequals(deny, "disable")) HML_WARN("level_deny: unknown value '%s' (disable | hide | login)", deny.c_str());
    r->base_disabled = lv_obj_has_state(obj, LV_STATE_DISABLED);
    r->base_hidden = lv_obj_is_hidden(obj);
    lv_obj_add_event_cb(obj, &Impl::on_access_press, static_cast<lv_event_code_t>(LV_EVENT_PRESSED | LV_EVENT_PREPROCESS), r.get());
    apply_access(*r);
    access_rules.push_back(std::move(r));
}

void Ui::Impl::apply_access(const AccessRule& r)
{
    const bool ok = users().allowed(r.level);
    if(r.deny == AccessRule::Deny::Disable) {
        if(!ok) lv_obj_add_state(r.obj, LV_STATE_DISABLED);
        else if(!r.base_disabled) lv_obj_remove_state(r.obj, LV_STATE_DISABLED);
    }
    else if(r.deny == AccessRule::Deny::Hide) {
        if(!ok) lv_obj_set_hidden(r.obj, true);
        else if(!r.base_hidden) lv_obj_set_hidden(r.obj, false);
    }
}

std::optional<Action> Ui::Impl::parse_action(const json& j)
{
    auto kind = jstr_opt(j, "action");
    if(!kind) { HML_WARN("action without \"action\" key"); return std::nullopt; }
    Action a;
    if(iequals(*kind, "goto")) {
        a.kind = ActionKind::Goto;
        a.screen = jstr(j, "screen", "");
        a.anim = jstr(j, "anim", "fade");
        return a;
    }
    if(iequals(*kind, "popup")) {
        a.kind = ActionKind::Popup;
        a.screen = jstr(j, "screen", "");
        if(a.screen.empty()) { HML_WARN("popup action without \"screen\""); return std::nullopt; }
        // "set": { "tag": value, ... } written before the popup opens (which machine it is about)
        if(const json* s = jget(j, "set"); s && s->is_object()) {
            for(auto it = s->begin(); it != s->end(); ++it) {
                Tag* t = tags().find(it.key());
                if(!t) { HML_WARN("popup '%s': unknown tag '%s' in \"set\"", a.screen.c_str(), it.key().c_str()); continue; }
                const json& v = it.value();
                a.sets.emplace_back(t, v.is_string() ? Value::string(v.get<std::string>()) : v.is_boolean() ? Value::number(v.get<bool>() ? 1 : 0, TagType::Bool)
                                                                                                : Value::number(jscalar_to_number(v)));
            }
        }
        return a;
    }
    if(iequals(*kind, "language")) {                     // switch the language ("next": the next one of the project)
        a.kind = ActionKind::Call;
        a.fn = "lang.set";
        a.arg = jstr(j, "lang", "next");
        return a;
    }
    if(iequals(*kind, "close")) { a.kind = ActionKind::Close; a.screen = jstr(j, "screen", ""); return a; }
    if(iequals(*kind, "back")) { a.kind = ActionKind::Back; return a; }
    if(iequals(*kind, "reload")) { a.kind = ActionKind::Reload; return a; }
    if(iequals(*kind, "exit")) { a.kind = ActionKind::Exit; return a; }
    if(iequals(*kind, "login") || iequals(*kind, "logout")) {   // user management (users.hpp)
        a.kind = ActionKind::Call;
        a.fn = iequals(*kind, "login") ? "user.login" : "user.logout";
        return a;
    }
    if(iequals(*kind, "system")) {                       // open the built-in system settings menu
        a.kind = ActionKind::Goto;
        a.screen = "__system";
        a.anim = jstr(j, "anim", "slide_left");
        return a;
    }
    if(iequals(*kind, "call")) {
        a.kind = ActionKind::Call;
        a.fn = jstr(j, "fn", "");
        a.arg = jstr(j, "arg", "");
        if(a.fn.empty()) { HML_WARN("call action without \"fn\""); return std::nullopt; }
        return a;
    }
    if(iequals(*kind, "script")) {                       // { "name": "<project script>" } or { "code": "<Lua>" }
        a.kind = ActionKind::Script;
        a.fn = jstr(j, "name", "");
        if(const json* code = jget(j, "code")) {
            if(code->is_string()) a.arg = code->get<std::string>();
            else if(code->is_array()) for(const json& line : *code) if(line.is_string()) a.arg += line.get<std::string>() + "\n";
        }
        if(a.fn.empty() && a.arg.empty()) { HML_WARN("script action without \"name\" or \"code\""); return std::nullopt; }
        if(!a.fn.empty()) { if(!scripts().has(a.fn)) HML_WARN("script action: unknown script '%s'", a.fn.c_str()); }
        else scripts().check(a.arg, "action");           // report syntax errors now, not at the first click
        return a;
    }
    if(iequals(*kind, "restart")) {
        a.kind = ActionKind::Restart;
        std::string what = jstr(j, "what", "");
        if(iequals(what, "app")) a.restart = RestartTarget::App;
        else if(iequals(what, "system") || iequals(what, "reboot")) a.restart = RestartTarget::System;
        else if(!what.empty()) HML_WARN("restart: unknown target '%s' (app | system)", what.c_str());
        return a;
    }

    std::string tagname = jstr(j, "tag", "");
    a.tag = tags().find(tagname);
    if(!a.tag) { HML_WARN("action '%s': unknown tag '%s'", kind->c_str(), tagname.c_str()); return std::nullopt; }
    if(iequals(*kind, "set")) {
        a.kind = ActionKind::Set;
        const json* v = jget(j, "value");
        if(v && v->is_string()) a.value = Value::string(v->get<std::string>());
        else if(v && v->is_boolean()) a.value = Value::number(v->get<bool>(), TagType::Bool);
        else a.value = Value::number(v ? jscalar_to_number(*v) : 0);
    }
    else if(iequals(*kind, "toggle")) a.kind = ActionKind::Toggle;
    else if(iequals(*kind, "inc")) { a.kind = ActionKind::Inc; a.by = jnum(j, "by", 1); }
    else if(iequals(*kind, "dec")) { a.kind = ActionKind::Dec; a.by = jnum(j, "by", 1); }
    else { HML_WARN("unknown action '%s'", kind->c_str()); return std::nullopt; }
    return a;
}

void Ui::Impl::parse_actions(lv_obj_t* obj, const json& w)
{
    static const struct { const char* key; lv_event_code_t ev; } tbl[] = {
        // (on_release first: its PRESSED handler makes the widget "held" before on_press runs, so that what on_press
        // could not write is known to the release - Held)
        { "on_release", LV_EVENT_RELEASED }, { "on_click", LV_EVENT_CLICKED }, { "on_press", LV_EVENT_PRESSED },
        { "on_long_press", LV_EVENT_LONG_PRESSED }, { "on_long_press_repeat", LV_EVENT_LONG_PRESSED_REPEAT },
        { "on_change", LV_EVENT_VALUE_CHANGED }, { "on_ready", LV_EVENT_READY },
    };
    for(const auto& t : tbl) {
        const json* acts = jget(w, t.key);
        if(!acts) continue;
        auto list = std::make_unique<ActionList>();
        // (a project cannot name a screen "__..." - Project::build_screens refuses it - so this is the runtime's own)
        list->system_screen = building && building->name.rfind("__system", 0) == 0;
        list->login_screen = building && building->name == "__login";
        if(acts->is_array()) {
            for(const json& j : *acts) if(auto a = parse_action(j)) list->actions.push_back(std::move(*a));
        }
        else if(acts->is_object()) {
            if(auto a = parse_action(*acts)) list->actions.push_back(std::move(*a));
        }
        lv_obj_set_clickable(obj, true);
        lv_obj_add_event_cb(obj, &Impl::on_action_event, t.ev, list.get());
        if(t.ev == LV_EVENT_RELEASED) {
            list->release = true;
            for(lv_event_code_t ev : { LV_EVENT_PRESSED, LV_EVENT_PRESS_LOST, LV_EVENT_DELETE }) lv_obj_add_event_cb(obj, &Impl::on_held_event, ev, list.get());
        }
        action_lists.push_back(std::move(list));
    }
}

} // namespace hml
