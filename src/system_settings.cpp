// The system settings: the registered pages, their tags ("sys.<page>.<key>"), applying a page, the actions a screen
// calls ("system.apply" / "system.refresh" / "system.leave" / "system.do"), the status line of a page, and which
// pages a project gets (register_builtin_pages). (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <chrono>
#include <cstring>
#include "screen_saver.hpp"
#include "script.hpp"
#include "project.hpp"
#include "tag.hpp"
#include "system_i18n.hpp"
#include "texts.hpp"
#include "operation_log.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "lvgl.h"

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

namespace hml {

// ================================================================ SystemSettings

void SystemSettings::add_page(std::unique_ptr<SettingsPage> page)
{
    if(!page) return;
    for(auto& p : pages_) {
        if(p->id() == page->id()) { HML_WARN("system: page '%s' registered twice, replacing", page->id().c_str()); p = std::move(page); return; }
    }
    pages_.push_back(std::move(page));
}

void SystemSettings::clear()
{
    pages_.clear();
    fields_.clear();
}

SettingsPage* SystemSettings::page(const std::string& id) const
{
    for(const auto& p : pages_) if(p->id() == id) return p.get();
    return nullptr;
}

std::vector<std::string> SystemSettings::page_ids() const
{
    std::vector<std::string> out;
    for(const auto& p : pages_) out.push_back(p->id());
    return out;
}

namespace {

TagType field_tag_type(SettingField::Type t)
{
    switch(t) {
        case SettingField::Type::Number: return TagType::Float;
        case SettingField::Type::Bool: return TagType::Bool;
        case SettingField::Type::Select: return TagType::Int;
        default: return TagType::String;
    }
}

Value field_value(const SettingField& f)
{
    switch(f.type) {
        case SettingField::Type::Number: return Value::number(std::atof(f.value.c_str()));
        case SettingField::Type::Bool: return Value::number((f.value == "1" || iequals(f.value, "true")) ? 1 : 0, TagType::Bool);
        case SettingField::Type::Select: {
            int idx = 0;
            for(size_t i = 0; i < f.options.size(); i++) if(f.options[i] == f.value) idx = static_cast<int>(i);
            return Value::number(idx, TagType::Int);
        }
        default: return Value::string(f.value);
    }
}

// Create the tag if needed, otherwise just update it. (The runtime's own write: a guarded tag takes it.)
// Every tag made here is a page's: guarded, unless it is on the allow-list (project_writable).
Tag* set_tag(const std::string& name, TagType type, const Value& v)
{
    Tag* t = tags().find(name);
    if(!t) t = tags().create(name, type, &v, false, 0, 0);
    else { TagGuardPass pass; t->set(v, nullptr); }
    if(t) t->set_guarded(!SystemSettings::project_writable(name));
    return t;
}

// What was refused for a guarded field: said once per tag (a script may try every few ms). Any thread.
void note_refused_write(const Tag& tag)
{
    static std::mutex lock;
    static std::set<std::string> said;
    {
        std::lock_guard<std::mutex> g(lock);
        if(!said.insert(tag.name()).second) return;
    }
    HML_WARN("system: a write to '%s' was refused: the tags of the system settings pages are typed by a person on the system settings screen (not "
             "written by a project's button, field, script, schedule, transfer or recipe, nor from the network) - open the page with the action \"system\"",
             tag.name().c_str());
}

} // namespace

// The pages that decide who may change this device (designers, runtime, SSH keys, remote viewing, users) and what it
// runs (Storage: a project from a USB memory, a backup with the device's passwords). They act only on a touch on
// their own screen (register_actions). (The tags of every page are written only on the system screens: create_tags.)
bool SystemSettings::guarded_page(const std::string& page_id)
{
    static const char* kPages[] = { "deploy", "keys", "remote", "users", "storage" };
    for(const char* p : kPages) if(page_id == p) return true;
    return false;
}

// The tags of the pages a project may write: an explicit, short list of TAGS (not pages). Everything else that is
// "sys.<page>.<key>" is closed - also on a page added later, without a line here.
bool SystemSettings::project_writable(const std::string& tag)
{
    static const char* kOpen[] = {
        // README "Sound": a mute button and a volume control on a project's own screen. They change how loud the
        // device is, nothing a person then confirms: no Apply takes them anywhere. (The Sound page is "soundcfg":
        // they are not its fields today. The lines keep them open should a page ever be called "sound".)
        "sys.sound.mute",
        "sys.sound.volume",
    };
    for(const char* t : kOpen) if(tag == t) return true;
    return false;
}

bool SystemSettings::page_tag(const std::string& tag) const
{
    if(tag.rfind("sys.", 0) != 0) return false;
    const size_t dot = tag.find('.', 4);
    return dot != std::string::npos && page(tag.substr(4, dot - 4)) != nullptr;
}

void SystemSettings::create_tags()
{
    // The fields of a page ("sys.remote.password", "sys.users.pin", "sys.driver_plc.host", "sys.mail.to" ...) are what
    // its Apply and its commands take. A script wrote them, a person pressed Apply on the page - and remote viewing was
    // open with the script's password (review 4 SEC5), the driver talked to another PLC, the mails went to another
    // address (#417). Its status line is what the person reads before pressing. They are written by the page itself
    // and by the widgets of the system settings screens while a person operates them, by nothing else: the tag store
    // asks here for every other write.
    const std::thread::id ui_thread = std::this_thread::get_id();
    tags().set_guard([ui_thread](const Tag& tag, const void*) {
        const bool person = std::this_thread::get_id() == ui_thread && ui().touched_on_system_screen() && !scripts().running();
        if(person) return true;
        note_refused_write(tag);
        if(std::this_thread::get_id() == ui_thread) {
            static std::set<std::string> logged;
            if(logged.insert(tag.name()).second) operation_log().record("system", "refused from the project", tag.name(), "write");
        }
        return false;
    });
    for(const auto& p : pages_) refresh(p->id());
    // the menu: which group of pages is shown, and one line about each page under its name
    if(!tags().find("sys.menu.tab")) set_tag("sys.menu.tab", TagType::Int, Value::number(0, TagType::Int));
    update_summaries();
    // Whatever else carries a page's name ("sys.mail.waiting", "sys.upload.error": made by the mail / upload module
    // before the pages) is the page's too. Default closed: by the name, not by a list of what to close.
    for(Tag* t : tags().all()) if(page_tag(t->name())) t->set_guarded(!project_writable(t->name()));
}

void SystemSettings::update_summaries()
{
    for(const auto& p : pages_) {
        std::string line;
        { TagGuardPass page_writes; line = p->summary(); }
        set_tag(tag_name(p->id(), "summary"), TagType::String, Value::string(sys_text(line)));
    }
}

void SystemSettings::refresh(const std::string& page_id)
{
    for(const auto& p : pages_) {
        if(!page_id.empty() && p->id() != page_id) continue;
        std::vector<SettingField> fields;
        { TagGuardPass page_writes; fields = p->fields(); }
        for(const SettingField& f : fields) {
            if(f.type == SettingField::Type::Select && f.live_options) {       // first the options, then the selection
                std::string joined;
                for(const std::string& o : f.options) joined += (joined.empty() ? "" : "\n") + sys_text(o);   // (what is chosen is its place in the list, so the words may change)
                set_tag(tag_name(p->id(), f.key + "__options"), TagType::String, Value::string(joined));
            }
            // (what a page only shows is a text: in the language of the system screens)
            if(f.type == SettingField::Type::Info) set_tag(tag_name(p->id(), f.key), TagType::String, Value::string(sys_text(f.value)));
            else set_tag(tag_name(p->id(), f.key), field_tag_type(f.type), field_value(f));
        }
        if(!tags().find(tag_name(p->id(), "status"))) set_tag(tag_name(p->id(), "status"), TagType::String, Value::string(""));
        if(!tags().find(tag_name(p->id(), "status_kind"))) set_tag(tag_name(p->id(), "status_kind"), TagType::Int, Value::number(0, TagType::Int));
        if(!tags().find(tag_name(p->id(), "status_on"))) set_tag(tag_name(p->id(), "status_on"), TagType::Bool, Value::number(0, TagType::Bool));
        if(!tags().find(tag_name(p->id(), "status_warn"))) set_tag(tag_name(p->id(), "status_warn"), TagType::Bool, Value::number(0, TagType::Bool));
        fields_[p->id()] = std::move(fields);
    }
}

// The screens of the system settings ask for "users.system_level". Their actions ask again: a
// button of a project screen (or a script) that calls "system.do" must not get around it.
static bool system_allowed(const char* what, const std::string& page_id)
{
    const int need = users().system_level();
    if(need <= 0 || users().level() >= need) return true;
    HML_WARN("system: %s '%s' refused: level %d is needed, the user has %d", what, page_id.c_str(), need, users().level());
    return false;
}

std::string SystemSettings::apply(const std::string& page_id)
{
    SettingsPage* p = page(page_id);
    if(!p) { HML_WARN("system: unknown page '%s'", page_id.c_str()); return "unknown page"; }
    if(!system_allowed("apply", page_id)) return "not allowed";
    if(!fields_.count(page_id)) refresh(page_id);

    std::map<std::string, std::string> values;
    for(const SettingField& f : fields_[page_id]) {
        Tag* t = tags().find(tag_name(page_id, f.key));
        if(!t) continue;
        Value v = t->get();
        switch(f.type) {
            case SettingField::Type::Number: values[f.key] = number_text(v.as_number()); break;
            case SettingField::Type::Bool: values[f.key] = v.truthy() ? "1" : "0"; break;
            case SettingField::Type::Select: {
                int idx = static_cast<int>(v.as_number());
                values[f.key] = (idx >= 0 && static_cast<size_t>(idx) < f.options.size()) ? f.options[static_cast<size_t>(idx)] : "";
                break;
            }
            default: values[f.key] = v.is_string() ? v.str : v.format(); break;
        }
    }
    // (a page writes its own tags - a line that shows a state, its status: here, in a command and in poll. The Tags
    // page writes the tag it is told, for a script too: a tag of the project - it refuses "sys." itself.)
    std::string msg;
    { TagGuardPass page_writes; msg = p->apply(values); }
    // A refused Apply of a page that says so keeps what was typed: the person corrects the one entry that is wrong - the
    // page was filled again with the settings as they are, and every other entry was gone with the wrong one (review 5,
    // U2). A password is taken out of its field all the same: it is never left in a tag.
    if(msg.empty() || msg.rfind("Saved.", 0) == 0 || !p->keeps_entries_when_refused()) refresh(page_id);
    else
        for(const SettingField& f : fields_[page_id])
            if(f.password) if(Tag* t = tags().find(tag_name(page_id, f.key))) { TagGuardPass page_writes; t->set_string("", nullptr); }
    set_status(page_id, msg.empty() ? "Applied" : msg, !msg.empty());
    if(msg.empty()) HML_INFO("system: page '%s' applied", page_id.c_str());
    else HML_WARN("system: page '%s': %s", page_id.c_str(), msg.c_str());
    return msg;
}

void SystemSettings::register_actions()
{
    // The pages that decide who may change this device (designers, runtime, SSH keys, remote viewing, users) and what it
    // runs (Storage: a project from a USB memory, a backup with the device's passwords) act only on a touch on their own
    // screen: a project's button, script or schedule could otherwise accept a designer, install a runtime or a project,
    // or set a PIN by itself, without anybody at the device.
    // The other pages change the device's settings (network, mail, uploads, drivers ...) only for a person's touch -
    // on a project's screen too (README: a button that applies the network: it applies what the page holds, its fields
    // are typed on the page only) - never for a script on a timer, a schedule or the start of the project. Tags are
    // the project's anyway: the tag pages (monitor, device) stay open to it.
    auto person_only = [](const std::string& page_id, const char* what) {
        static const char* kOpen[] = { "monitor", "device" };
        bool open = false;
        const bool guarded = guarded_page(page_id);
        for(const char* p : kOpen) open = open || page_id == p;
        if(guarded ? ui().touched_on_system_screen() : (open || ui().touched_by_person())) return false;
        static std::set<std::string> said;                       // (a script may try every few ms: said once per page)
        if(!said.insert(page_id).second) return true;
        HML_WARN("system: %s for '%s' refused: only a person on the system settings screen can do this (not a project's button, script or schedule)", what, page_id.c_str());
        operation_log().record("system", "refused from the project", page_id, what);
        return true;
    };
    ui().register_action("system.apply", [this, person_only](const std::string& arg) { if(!person_only(arg, "apply")) apply(arg); });
    ui().register_action("system.refresh", [this](const std::string& arg) { leave_warned_.clear(); refresh(arg); });
    ui().register_action("system.leave", [this](const std::string& arg) { leave(arg); });
    ui().register_action("system.do", [this, person_only](const std::string& arg) {
        size_t a = arg.find(':'), b = a == std::string::npos ? a : arg.find(':', a + 1);
        if(a == std::string::npos) { HML_WARN("system.do: expected \"<page>:<command>\", got '%s'", arg.c_str()); return; }
        if(person_only(arg.substr(0, a), "a command")) return;
        command(arg.substr(0, a), arg.substr(a + 1, b == std::string::npos ? b : b - a - 1), b == std::string::npos ? "" : arg.substr(b + 1));
    });
}

std::vector<std::pair<std::string, Value>> SystemSettings::typed(const std::string& page_id) const
{
    std::vector<std::pair<std::string, Value>> out;
    const SettingsPage* p = const_cast<SystemSettings*>(this)->page(page_id);
    auto it = fields_.find(page_id);
    if(!p || !p->has_apply() || it == fields_.end()) return out;
    for(const SettingField& f : it->second) {
        if(f.type == SettingField::Type::Info) continue;
        const Tag* t = tags().find(tag_name(page_id, f.key));
        if(t && t->get().format() != field_value(f).format()) out.emplace_back(f.key, t->get());
    }
    return out;
}

void SystemSettings::leave(const std::string& page_id)
{
    // (Back threw away what was typed and not applied, without a word)
    if(!typed(page_id).empty() && leave_warned_ != page_id) {
        leave_warned_ = page_id;
        set_status(page_id, "Not applied: press Apply, or press Back again to leave without applying.", true);
        return;
    }
    leave_warned_.clear();
    ui().back();
}

void SystemSettings::command(const std::string& page_id, const std::string& cmd, const std::string& arg)
{
    SettingsPage* p = page(page_id);
    if(!p) { HML_WARN("system: unknown page '%s'", page_id.c_str()); return; }
    if(!system_allowed("command for", page_id)) return;
    if(cmd == "status_dismiss") { set_status(page_id, "", false); return; }      // (a touch on the message)
    // What was typed into the fields and not applied yet: a command (a test mail, Send now ...) refreshed the page and
    // threw it away without a word, and ran with the settings as they were. It is kept, and the page says so.
    const std::vector<std::pair<std::string, Value>> typed = this->typed(page_id);
    leave_warned_.clear();
    { TagGuardPass page_writes; p->command(cmd, arg); }
    // A row was picked on a page whose form is at the top of its list: on a small screen the
    // list may be scrolled so far that the form is out of sight, and nothing would seem to happen.
    if(p->picks_row(cmd))
        if(auto cur = ui().current_screen(); cur && *cur == page_screen(page_id))
            if(lv_obj_t* scr = lv_screen_active(); scr && lv_obj_get_child_count(scr) > 1) lv_obj_scroll_to_y(lv_obj_get_child(scr, 1), 0, LV_ANIM_ON);
    refresh(page_id);
    for(const auto& [key, v] : typed) if(Tag* t = tags().find(tag_name(page_id, key))) { TagGuardPass pass; t->set(v, nullptr); }
    translate_status(page_id);
    if(!typed.empty() && !p->picks_row(cmd)) {
        const std::string said = status_shown_[page_id], note = sys_text("Your changes are not applied yet: press Apply first (this used the settings as they were).");
        set_status(page_id, said.empty() ? note : note + "\n" + said, true);
    }
}

// What a page says in its status line is written by the page, in English: here it is put into
// the language of the system screens (once: a text that is translated already is not in the table).
// Also: is it something that went wrong? Then the line is shown in the colour of a warning;
// "Saved." and the like are not (a line that is always amber says nothing by being amber).
bool status_is_problem(const std::string& english)
{
    // What went well is a short list; everything else a page says after a command is that
    // something is missing or went wrong. (The other way round - a list of what is wrong - let
    // "PIN: 4 to 8 digits" through as good news: a new message is amber until it is put here.)
    if(english.empty()) return false;
    static const char* kStarts[] = { "Applied", "Saved", "Installed.", "Restarting", "Backup written", "You can take", "Writing",
                                     "A project was received and installed", "A new runtime was received", "The password was removed",
                                     "A test mail is on its way", "Change the level", "sent " };
    for(const char* s : kStarts) if(english.rfind(s, 0) == 0) return false;
    for(const char* s : { "' changed.", "' added.", "' deleted." })
        if(english.size() >= std::strlen(s) && english.compare(english.size() - std::strlen(s), std::string::npos, s) == 0) return false;
    if(english.find(" file(s) are on their way") != std::string::npos) return false;
    // "temp = 21.5": a value was written ("... is not a value ..." has no " = "). But not when it
    // is another value than the one that was typed (99999 into a tag that goes to 100): the
    // operator has to see that what is there now is not what was asked for.
    if(english.find("kept inside the limits") != std::string::npos) return true;
    if(english.find(" = ") != std::string::npos && english.find("not") == std::string::npos) return false;
    return true;
}

void SystemSettings::translate_status(const std::string& page_id)
{
    Tag* t = tags().find(tag_name(page_id, "status"));
    if(!t) return;
    const std::string now = t->get().str;
    auto shown = status_shown_.find(page_id);
    if(shown != status_shown_.end() && shown->second == now) return;       // (what was put there by this function)
    set_status(page_id, now, status_is_problem(now));
}

void SystemSettings::set_status(const std::string& page_id, const std::string& english, bool problem)
{
    const std::string text = sys_text(english);
    status_shown_[page_id] = text;
    set_tag(tag_name(page_id, "status"), TagType::String, Value::string(text));
    set_tag(tag_name(page_id, "status_warn"), TagType::Bool, Value::number(problem && !english.empty() ? 1 : 0, TagType::Bool));
    set_tag(tag_name(page_id, "status_on"), TagType::Bool, Value::number(english.empty() ? 0 : 1, TagType::Bool));
    // News goes away by itself after a few seconds (the strip lies over the end of the list);
    // what went wrong, and what is still going on ("Writing ..."), stays until it is touched or replaced.
    const bool busy = !problem && english.find("...") != std::string::npos;
    set_tag(tag_name(page_id, "status_kind"), TagType::Int, Value::number(english.empty() ? 0 : problem ? 2 : busy ? 3 : 1, TagType::Int));
    const bool stays = english.empty() || problem || busy;
    if(stays) status_until_.erase(page_id);
    else status_until_[page_id] = std::chrono::steady_clock::now() + std::chrono::seconds(5);
}

void SystemSettings::poll()
{
    for(const auto& p : pages_) {
        bool changed = false;
        { TagGuardPass page_writes; changed = p->poll(); }
        if(changed) refresh(p->id());
        translate_status(p->id());
    }
    for(auto it = status_until_.begin(); it != status_until_.end();) {
        if(std::chrono::steady_clock::now() < it->second) { ++it; continue; }
        const std::string page_id = it->first;
        it = status_until_.erase(it);
        set_status(page_id, "", false);
    }
    // the lines under the names in the menu follow what happens (about once a second, while it is shown)
    if(++summary_ticks_ % 4 == 0 && ui().current_screen().value_or("") == menu_screen()) update_summaries();
}

SystemSettings& system_settings()
{
    static SystemSettings inst;
    return inst;
}

void choose_system_language(Project& proj)
{
    // what the project says, else the language it is shown in, else - no languages - Japanese
    // for a project whose title is written in Japanese
    std::string want = jstr(proj.root(), "system_language", "");
    if(want.empty()) {
        if(!texts().languages().empty()) want = texts().language();
        else {
            const std::string& title = proj.info().title;
            want = std::any_of(title.begin(), title.end(), [](char c) { return static_cast<unsigned char>(c) >= 0xE3; }) ? "ja" : "en";   // (kana and kanji start with E3..E9 in UTF-8)
        }
    }
    // only when the project's font can show it: without the characters there would be empty boxes
    system_settings().set_light(!proj.info().dark);
    // (a language the system screens do not have, "fr": English)
    if(const std::string need = system_language_sample(want); !need.empty() && !font_file_has(need)) want = "en";
    set_system_language(want);
}

void register_builtin_pages(SystemSettings& s, Project& proj)
{
    s.clear();
    choose_system_language(proj);
    {   // what is chosen or pressed has the colour of the project
        const lv_color_t c = proj.info().primary;
        s.set_accent(vformat("#%02x%02x%02x", c.red, c.green, c.blue));
    }
    s.add_page(make_about_page(proj));
    s.add_page(make_network_page());
    s.add_page(make_time_page());
    s.add_page(make_display_page());
    if(auto up = make_users_page()) s.add_page(std::move(up));
    if(auto keys = make_keys_page(proj)) s.add_page(std::move(keys));
    add_driver_pages(s, proj);
    if(const json* so = proj.section("sound"); so && so->is_object()) s.add_page(make_sound_page());
    if(const json* tr = proj.section("transfers"); tr && tr->is_array() && !tr->empty()) s.add_page(make_transfers_page());
    if(const json* ml = proj.section("mail"); ml && ml->is_object()) s.add_page(make_mail_page());
    if(const json* rm = proj.section("remote"); rm && rm->is_object()) s.add_page(make_remote_page());
    if(const json* up = proj.section("uploads"); up && up->is_array() && !up->empty()) s.add_page(make_upload_page());
    if(const json* sc = proj.section("schedules"); sc && sc->is_array() && !sc->empty()) s.add_page(make_schedule_page());
    s.add_page(make_monitor_page());
    if(has_device_driver(proj.drivers_config())) s.add_page(make_device_page());
    s.add_page(make_deploy_page(proj));
    s.add_page(make_storage_page(proj));
    if(const json* ol = proj.section("operation_log"); ol && ol->is_object()) s.add_page(make_operation_log_page());
    if(const json* sl = proj.section("system_log"); sl && sl->is_object()) s.add_page(make_system_log_page());
}

} // namespace hml
