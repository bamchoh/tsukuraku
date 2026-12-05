// `hml_runtime --check`, the sections of project.json other than the drivers and the screens: one function for each
// (scripts, alarms, recipes, screen saver, locale, system_language, system_access, remote, mail, uploads, scanner,
// transfers, sound, schedules). check_project() calls them in its order. (The parts of the check: see check_internal.hpp.)
#include "check_internal.hpp"
#include "device_state.hpp"
#include "alarm.hpp"
#include "data_transfer.hpp"
#include "mail.hpp"
#include "schedule.hpp"
#include "sound.hpp"
#include "system_i18n.hpp"
#include "upload.hpp"

namespace hml {
inline namespace check_detail {

// ---- "@ID" in the texts of sys.recipe.status and in the names of the user levels
void check_text_ids(Checker& c, const json& root)
{
    if(const json* rc = jget(root, "recipes")) if(const json* ms = jget(*rc, "messages"); ms && ms->is_object()) {
        static const std::set<std::string> keys{ "written", "written_checking", "checked", "differs", "not_checked", "saved", "deleted", "not_written",
                                                 "not_saved", "not_deleted", "no_recipe", "unknown_book", "bad_name", "too_many" };
        for(auto it = ms->begin(); it != ms->end(); ++it) {
            if(!keys.count(it.key())) c.add("recipes.messages", "unknown key \"" + it.key() + "\" (ignored by the runtime)");
            else c.text_id("recipes.messages", it.key(), it.value());
        }
    }
    if(const json* us = jget(root, "users")) if(const json* lv = jget(*us, "levels"); lv && lv->is_array())
        for(size_t i = 0; i < lv->size(); i++) c.text_id("users.levels", "[" + std::to_string(i) + "]", (*lv)[i]);
}

// ---- recipe books: the tags of the items, the "@ID" of their labels
void check_recipe_books(Checker& c, const json& root)
{
    if(const json* rc = jget(root, "recipes")) if(const json* bs = jget(*rc, "books"); bs && bs->is_array())
        for(size_t i = 0; i < bs->size(); i++) {
            const json* items = jget((*bs)[i], "items");
            if(!items || !items->is_array()) continue;
            const std::string where = "recipes.books[" + std::to_string(i) + "] (" + jstr((*bs)[i], "name", "?") + ")";
            for(const json& it : *items) {
                c.need_tag(where, "items", it.is_object() ? it.value("tag", json("")) : it);
                if(it.is_object()) if(const json* l = jget(it, "label")) c.text_id(where, "items.label", *l);
            }
        }
}

// ---- scripts: how often, which screen, which file
void check_scripts(Checker& c, const json& root)
{
    if(const json* sc = jget(root, "scripts"); sc && sc->is_array())
        for(size_t i = 0; i < sc->size(); i++) {
            const json& s = (*sc)[i];
            if(!s.is_object()) continue;
            const std::string where = "scripts[" + std::to_string(i) + "] (" + jstr(s, "name", "?") + ")";
            const std::string trig = jstr(s, "trigger", "manual");
            if(trig == "interval" && jnum(s, "interval_ms", 1000) < 10) c.add(where, "interval_ms: 10 or more (the runtime takes 10: a hundred runs a second)");
            if((trig == "screen_show" || trig == "screen_hide") && !c.screens.count(jstr(s, "screen", "")))
                c.add(where, trig + ": unknown screen \"" + jstr(s, "screen", "") + "\" (it never runs)");
            if(const std::string f = jstr(s, "file", ""); !f.empty()) {
                std::string n = f;
                for(char& ch : n) if(ch == '\\') ch = '/';
                if(n[0] == '/' || (n.size() > 1 && n[1] == ':') || n == ".." || n.rfind("../", 0) == 0 || n.find("/../") != std::string::npos)
                    c.add(where, "file: \"" + f + "\" is outside the project folder (not run)");
            }
        }
}

// ---- alarms: a condition that can be met
void check_alarms(Checker& c, const json& root)
{
    if(const json* al = jget(root, "alarms")) if(const json* items = jget(*al, "items"); items && items->is_array())
        for(size_t i = 0; i < items->size(); i++) {
            const json& a = (*items)[i];
            if(!a.is_object()) continue;
            const std::string where = "alarms.items[" + std::to_string(i) + "] (" + jstr(a, "name", "?") + ")";
            // (a misspelt "delay_ms" or "deadband" did nothing, and was not said)
            static const std::set<std::string> keys{ "name", "tag", "condition", "value", "value_tag", "message", "severity", "equipment", "ack",
                                                     "enabled", "delay_ms", "clear_delay_ms", "deadband", "shelvable", "first_out",
                                                     "suppress_tag", "suppress_condition", "suppress_value", "procedure" };
            for(auto k = a.begin(); k != a.end(); ++k) if(!k.key().empty() && k.key()[0] != '_' && !keys.count(k.key())) c.add(where, "unknown key \"" + k.key() + "\" (ignored by the runtime)");
            for(const char* k : { "delay_ms", "clear_delay_ms", "deadband" })
                if(const json* v = jget(a, k); v && (!v->is_number() || v->get<double>() < 0)) c.add(where, std::string(k) + ": a number of 0 or more");
            static const std::set<std::string> conds{ "true", "false", "eq", "ne", "gt", "lt", "ge", "le" };
            // suppressed by design: a tag that is known, and a condition that is one
            if(const json* st = jget(a, "suppress_tag"); st && st->is_string() && !st->get<std::string>().empty()) {
                c.need_tag(where, "suppress_tag", *st);
                const std::string sc = jstr(a, "suppress_condition", "true");
                if(!conds.count(sc)) c.add(where, "suppress_condition: \"" + sc + "\" is not true, false, eq, ne, gt, lt, ge or le");
                else if(sc != "true" && sc != "false" && !a.contains("suppress_value")) c.add(where, "suppress_condition \"" + sc + "\" needs \"suppress_value\" (it compares with 0)");
            }
            else if(a.contains("suppress_condition") || a.contains("suppress_value")) c.add(where, "suppress_condition / suppress_value without suppress_tag: never suppressed");
            // the procedure: steps of a text and / or a picture of the project, a contact
            if(const json* p = jget(a, "procedure")) {
                const json* steps = p->is_object() ? jget(*p, "steps") : nullptr;
                if(!steps || !steps->is_array() || steps->empty()) c.add(where, "procedure: needs \"steps\", a list of { \"text\", \"image\" }");
                else {
                    if(steps->size() > kAlarmProcedureMaxSteps) c.add(where, "procedure: more than " + std::to_string(kAlarmProcedureMaxSteps) + " steps (the rest are not shown)");
                    for(size_t k = 0; k < steps->size(); k++) {
                        const json& st = (*steps)[k];
                        const std::string sw = "procedure.steps[" + std::to_string(k) + "]";
                        if(st.is_string()) { c.text_id(where, sw, st); continue; }
                        if(!st.is_object()) { c.add(where, sw + ": a text, or { \"text\", \"image\" }"); continue; }
                        for(auto it = st.begin(); it != st.end(); ++it) if(it.key() != "text" && it.key() != "image" && it.key()[0] != '_') c.add(where, sw + ": unknown key \"" + it.key() + "\" (ignored by the runtime)");
                        if(jstr(st, "text", "").empty() && jstr(st, "image", "").empty()) c.add(where, sw + ": neither text nor image (left out)");
                        if(const json* t = jget(st, "text")) c.text_id(where, sw + ".text", *t);
                        c.need_image(where, sw + ".image", jstr(st, "image", ""));
                    }
                }
                if(p->is_object()) {
                    for(auto it = p->begin(); it != p->end(); ++it) if(it.key() != "steps" && it.key() != "contact" && it.key()[0] != '_') c.add(where, "procedure: unknown key \"" + it.key() + "\" (ignored by the runtime)");
                    if(const json* ct = jget(*p, "contact")) c.text_id(where, "procedure.contact", *ct);
                }
            }
            const std::string cond = jstr(a, "condition", "true");
            if(!conds.count(cond)) { c.add(where, "condition: \"" + cond + "\" is not true, false, eq, ne, gt, lt, ge or le"); continue; }
            const bool compare = cond != "true" && cond != "false";
            if(compare && !a.contains("value") && !a.contains("value_tag")) c.add(where, "condition \"" + cond + "\" needs \"value\" or \"value_tag\" (it compares with 0)");
            if(compare && cond != "eq" && cond != "ne") {
                auto t = c.tag_types.find(jstr(a, "tag", ""));
                if(t != c.tag_types.end() && t->second == "string") c.add(where, "condition \"" + cond + "\" on a text tag compares it as a number");
            }
        }
}

// ---- recipes: the values a recipe holds
void check_recipes(Checker& c, const json& root)
{
    if(const json* rc = jget(root, "recipes")) if(const json* bs = jget(*rc, "books"); bs && bs->is_array())
        for(size_t bi = 0; bi < bs->size(); bi++) {
            const json& b = (*bs)[bi];
            const std::string where = "recipes.books[" + std::to_string(bi) + "] (" + jstr(b, "name", "?") + ")";
            std::set<std::string> items, names;
            if(const json* it = jget(b, "items"); it && it->is_array())
                for(const json& x : *it) items.insert(x.is_string() ? x.get<std::string>() : jstr(x, "tag", ""));
            if(const json* rs = jget(b, "recipes"); rs && rs->is_array())
                for(const json& r : *rs) {
                    const std::string rn = jstr(r, "name", "");
                    if(!names.insert(rn).second) c.add(where, "recipe \"" + rn + "\" is there twice");
                    const json* vals = jget(r, "values");
                    if(!vals || !vals->is_object()) continue;
                    for(auto v = vals->begin(); v != vals->end(); ++v) {
                        const std::string at = "recipe \"" + rn + "\": " + v.key();
                        if(!items.count(v.key())) { c.add(where, at + " is not an item of the book (never written)"); continue; }
                        c.check_value_for(where, at, v.key(), v.value(), false);
                        if(auto rg = c.tag_range.find(v.key()); rg != c.tag_range.end() && v.value().is_number()) {
                            const double x = v.value().get<double>();
                            if(x < rg->second.first || x > rg->second.second) c.add(where, at + ": " + v.value().dump() + " is outside the tag's min .. max (the recipe is not written)");
                        }
                    }
                }
        }
}

// ---- screen saver
void check_screen_saver(Checker& c, const json& root)
{
    if(const json* ss = jget(root, "screen_saver")) {
        if(!ss->is_object()) c.add("screen_saver", "an object { \"after_s\": ... }");
        else {
            for(auto k = ss->begin(); k != ss->end(); ++k) {
                if(k.key().empty() || k.key()[0] == '_') continue;
                if(k.key() != "after_s" && k.key() != "wake_on_alarm" && k.key() != "logout") c.add("screen_saver", "unknown key \"" + k.key() + "\" (ignored by the runtime)");
                else if(k.key() != "after_s" && !k.value().is_boolean()) c.add("screen_saver", k.key() + ": true or false");
            }
            if(const json* a = jget(*ss, "after_s"); a && (!a->is_number() || a->get<double>() < 0)) c.add("screen_saver", "after_s: seconds, 0 or more (0 = never)");
        }
    }
}

// the screen the project starts with: one that exists, not a popup
void check_start_screen(Checker& c, const json& root)
{
    const std::string start = jstr(root, "start_screen", "");
    if(!start.empty() && !c.screens.count(start)) c.add("start_screen", "unknown screen \"" + start + "\"");
    else if(c.popups.count(start)) c.add("start_screen", "\"" + start + "\" is a popup");
}

// ---- locale: how dates and numbers are written on the screen
void check_locale(Checker& c, const json& root)
{
    if(const json* lo = jget(root, "locale")) {
        if(!lo->is_object()) c.add("locale", "\"locale\" is { \"date\": \"dmy\", \"decimal\": \",\" }");
        else {
            for(auto k = lo->begin(); k != lo->end(); ++k)
                if(!k.key().empty() && k.key()[0] != '_' && k.key() != "date" && k.key() != "decimal") c.add("locale", "unknown key \"" + k.key() + "\"");
            const std::string date = jstr(*lo, "date", "ymd"), dec = jstr(*lo, "decimal", ".");
            if(date != "ymd" && date != "dmy" && date != "mdy") c.add("locale", "date: \"" + date + "\" is not ymd, dmy or mdy");
            if(dec != "." && dec != ",") c.add("locale", "decimal: \"" + dec + "\" is not \".\" or \",\"");
        }
    }
}

// ---- system_language: the language of the system screens
void check_system_language(Checker& c, const json& root)
{
    if(const json* sl = jget(root, "system_language")) {
        const std::string lang = sl->is_string() ? sl->get<std::string>() : std::string();
        const auto& known = system_languages();
        if(std::find(known.begin(), known.end(), lang) == known.end()) c.add("system_language", "\"system_language\" is \"en\", \"ja\", \"de\" or \"zh\"");
        else if(!system_language_sample(lang).empty() && jstr(jget(root, "font") && jget(root, "font")->is_object() ? *jget(root, "font") : json::object(), "file", "").empty())
            c.add("system_language", "\"" + lang + "\" needs a font file with its letters (\"font\": { \"file\": ... }): without one the system screens stay in English");
    }
}

// ---- system_access: the corner that opens the system settings; a project that leaves no way to them
void check_system_access(Checker& c, const json& root, const std::vector<Screen>& screens)
{
    {
        std::string hold = "top_left";
        if(const json* sa = jget(root, "system_access")) {
            if(!sa->is_object()) c.add("system_access", "\"system_access\" is { \"hold\": \"top_left\", \"hold_s\": 3 }");
            else {
                static const std::vector<std::string> keys = access_keys_of("system_access");
                static const std::set<std::string> known(keys.begin(), keys.end()), corners{ "top_left", "top_right", "bottom_left", "bottom_right", "none" };
                for(auto k = sa->begin(); k != sa->end(); ++k)
                    if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add("system_access", "unknown key \"" + k.key() + "\"");
                hold = jstr(*sa, "hold", "top_left");
                if(!corners.count(hold)) c.add("system_access", "hold: \"" + hold + "\" is not top_left, top_right, bottom_left, bottom_right or none");
                if(const json* hs = jget(*sa, "hold_s"); hs && (!hs->is_number() || jnum(*sa, "hold_s", 3) < 2 || jnum(*sa, "hold_s", 3) > 10)) c.add("system_access", "hold_s is 2..10 (seconds)");
            }
        }
        if(hold == "none") {
            // (looked for as text: an action of any widget or event, or a script that goes there)
            bool way = false;
            for(const Screen& s : screens) {
                std::string text = s.def.dump();
                way = way || text.find("\"action\":\"system\"") != std::string::npos;
            }
            if(const json* sc = jget(root, "scripts")) way = way || sc->dump().find("__system") != std::string::npos;
            if(!way) c.add("system_access", "\"hold\": \"none\" and no { \"action\": \"system\" } on any screen: the system settings cannot be opened on the device (System > Deploy, Storage, Keys, Driver ... are out of reach there)");
        }
    }
}

// ---- remote (VNC): who may connect is the device's, not the project's
void check_remote(Checker& c, const json& root)
{
    // (a project.local.json that came with the folder - a zip, a git clone: its author's VNC password would open this
    // device; device_state.hpp)
    if(const LocalFile lf = local_file_info((c.dir / "project.local.json").u8string()); lf.remote && !lf.remote_used)
        c.add("project.local.json", std::string("\"remote\": ") + (lf.remote_open ? "remote viewing (VNC) with a password" : "settings of remote viewing") +
              " that this device did not set (the file came with the project folder, or was edited by hand): not used. Set it at System > Remote, or take \"remote\" out of the file.");
    if(const json* rm = jget(root, "remote")) {
        if(!rm->is_object()) c.add("remote", "\"remote\" is { \"enabled\": true, \"port\": 5900, \"view_only\": false }");
        else {
            static const std::set<std::string> known{ "enabled", "port", "password", "view_only" };
            for(auto k = rm->begin(); k != rm->end(); ++k)
                if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add("remote", "unknown key \"" + k.key() + "\"");
            if(const json* port = jget(*rm, "port"); port && (!port->is_number() || jnum(*rm, "port", 5900) < 0 || jnum(*rm, "port", 5900) > 65535)) c.add("remote", "port is 0..65535");
            if(!jstr(*rm, "password", "").empty()) c.add("remote", "\"password\" is not used: the password of the VNC server is set on the device (System > Remote; kept in project.local.json). Until then only the device itself (127.0.0.1) can connect. Take it out of the project");
        }
    }
}

// ---- mail: a server, addresses that are addresses; what should not be in a project file
void check_mail(Checker& c, const json& root)
{
    if(const json* ml = jget(root, "mail")) {
        MailConfig mc;
        for(const std::string& p : mail_parse(*ml, nullptr, mc)) c.add("mail", p);
        if(ml->is_object()) {
            static const std::set<std::string> known{ "host", "port", "security", "username", "password", "from", "to", "verify", "ca_file", "timeout_ms", "retry_s", "retries", "queue", "alarms", "enabled" };
            for(auto k = ml->begin(); k != ml->end(); ++k)
                if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add("mail", "unknown key \"" + k.key() + "\"");
            if(!jstr(*ml, "password", "").empty()) c.add("mail", "the password is in the project file: everybody who gets the project can read it. Better: leave it out and set it on the device (System > Mail; kept in project.local.json)");
            if(jstr(*ml, "security", "starttls") == "none") c.add("mail", "\"security\": \"none\": the mails" + std::string(jstr(*ml, "username", "").empty() ? "" : ", the user name and the password") + " can be read on the network");
            if(!jbool(*ml, "verify", true)) c.add("mail", "\"verify\": false: the certificate of the server is not checked (anybody can pose as the server)");
            if(const std::string ca = jstr(*ml, "ca_file", ""); !ca.empty()) {
                std::error_code ec;
                if(c.inside(ca) && !fs::is_regular_file(c.dir / fs::u8path(ca), ec)) c.add("mail", "ca_file: no file \"" + ca + "\"");
            }
            if(const json* al = jget(*ml, "alarms"); al && al->is_object()) {
                static const std::set<std::string> ak{ "events", "severities", "min_interval_s", "subject", "body" };
                for(auto k = al->begin(); k != al->end(); ++k) if(!k.key().empty() && k.key()[0] != '_' && !ak.count(k.key())) c.add("mail", "alarms: unknown key \"" + k.key() + "\"");
                if(!c.has_alarms && !(al->contains("events") && (*al)["events"].is_array() && (*al)["events"].empty())) c.add("mail", "alarms are to be mailed, but the project has no \"alarms\"");
            }
        }
    }
}

// ---- uploads: where to, which logs; what should not be in a project file
void check_uploads(Checker& c, const json& root)
{
    if(const json* up = jget(root, "uploads")) {
        if(!up->is_array()) c.add("uploads", "a list is needed");
        else {
            std::set<std::string> names, groups;
            if(const json* dl = jget(root, "data_log"); dl && dl->is_object()) if(const json* gs = jget(*dl, "groups"); gs && gs->is_array())
                for(const json& g : *gs) groups.insert(jstr(g, "name", ""));
            if(up->size() > kUploadTargetsMax) c.add("uploads", "more than " + std::to_string(kUploadTargetsMax) + " uploads (the rest is not used)");
            for(size_t i = 0; i < up->size(); i++) {
                const json& u = (*up)[i];
                const std::string where = "uploads[" + std::to_string(i) + "]" + (u.is_object() && u.contains("name") && u["name"].is_string() ? " (" + u["name"].get<std::string>() + ")" : "");
                UploadTarget t;
                std::string err;
                if(!upload_parse(u, nullptr, t, &err)) { c.add(where, err); continue; }
                if(!names.insert(t.name).second) c.add(where, "the name is used twice");
                static const std::set<std::string> known{ "name", "url", "method", "username", "password", "logs", "verify", "ca_file", "timeout_ms", "retry_s", "retries", "keep", "enabled" };
                for(auto k = u.begin(); k != u.end(); ++k) if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add(where, "unknown key \"" + k.key() + "\"");
                if(!t.password.empty()) c.add(where, "the password is in the project file: everybody who gets the project can read it. Better: leave it out and set it on the device (System > Upload; kept in project.local.json)");
                if(!t.url.secure()) c.add(where, t.url.scheme + ":// is not secured: the files" + std::string(t.username.empty() ? "" : ", the user name and the password") + " can be read on the network (https:// secures them)");
                else if(!t.tls.verify) c.add(where, "\"verify\": false: the certificate of the server is not checked (anybody can pose as the server)");
                if(!t.tls.ca_file.empty()) {
                    std::error_code ec;
                    if(c.inside(t.tls.ca_file) && !fs::is_regular_file(c.dir / fs::u8path(t.tls.ca_file), ec)) c.add(where,"ca_file: no file \"" + t.tls.ca_file + "\"");
                }
                for(const std::string& l : t.logs) {
                    if(l.rfind("data:", 0) == 0) { if(!groups.count(l.substr(5))) c.add(where, "logs: the data log has no group \"" + l.substr(5) + "\""); }
                    else if(l == "alarms") { if(!c.has_alarms) c.add(where, "logs: the project has no \"alarms\""); }
                    else if(!c.log_sections.count(l)) c.add(where, "logs: the project has no \"" + l + "_log\" (nothing is recorded to send)");
                }
            }
        }
    }
}

// a reader that types (scanner.hpp)
void check_scanner(Checker& c, const json& root)
{
    if(const json* sc = jget(root, "scanner")) {
        if(!sc->is_object()) c.add("scanner", "an object { \"tag\": ..., \"on_scan\": [ ... ] }");
        else {
            for(auto k = sc->begin(); k != sc->end(); ++k) {
                static const std::set<std::string> known{ "enabled", "tag", "on_scan", "gap_ms", "min_length", "end", "pcsc" };
                if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add("scanner", "unknown key \"" + k.key() + "\" (ignored by the runtime)");
            }
            if(sc->contains("tag")) c.need_tag("scanner", "tag", (*sc)["tag"]);
            if(const json* e = jget(*sc, "end"); e && !(e->is_string() && (e->get<std::string>() == "enter" || e->get<std::string>() == "timeout")))
                c.add("scanner", "end: \"enter\" (default) or \"timeout\"");
            for(const char* n : { "gap_ms", "min_length" })
                if(const json* v = jget(*sc, n); v && (!v->is_number() || v->get<double>() < 1)) c.add("scanner", std::string(n) + ": a number, 1 or more");
            if(const json* a = jget(*sc, "on_scan")) c.check_actions("scanner", "on_scan", *a);
        }
    }
}

// ---- transfers: tags that exist, no rings
void check_transfers(Checker& c, const json& root)
{
    if(const json* tr = jget(root, "transfers")) {
        if(!tr->is_array()) c.add("transfers", "a list is needed");
        else {
            std::set<std::string> names;
            std::vector<TransferItem> good;
            std::vector<std::string> where_of;
            if(tr->size() > kTransferMax) c.add("transfers", "more than " + std::to_string(kTransferMax) + " transfers (the rest is not run)");
            for(size_t i = 0; i < tr->size(); i++) {
                const json& t = (*tr)[i];
                const std::string where = "transfers[" + std::to_string(i) + "]" + (t.is_object() && t.contains("name") && t["name"].is_string() ? " (" + t["name"].get<std::string>() + ")" : "");
                TransferItem item;
                std::string err;
                if(!transfer_parse(t, item, &err)) { c.add(where, err); continue; }
                if(!names.insert(item.name).second) { c.add(where, "the name is used twice"); continue; }
                for(auto k = t.begin(); k != t.end(); ++k) {
                    static const std::set<std::string> known{ "name", "from", "to", "trigger", "every_ms", "scale", "offset", "out_of_range", "enabled", "when" };
                    if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add(where, "unknown key \"" + k.key() + "\"");
                }
                c.need_tag(where, "from", t["from"]);
                c.need_tag(where, "to", t["to"]);
                if(item.when.op != TransferCond::Op::None) {
                    c.need_tag(where, "when", json(item.when.tag));
                    if(!item.when.other_tag.empty()) c.need_tag(where, "when", json(item.when.other_tag));
                }
                if(!item.cyclic && t.contains("every_ms")) c.add(where, "\"every_ms\" has no meaning without \"trigger\": \"cyclic\"");
                good.push_back(item);
                where_of.push_back(where);
            }
            const std::vector<std::string> rings = transfer_rings(good);
            for(size_t i = 0; i < good.size(); i++)
                if(std::find(rings.begin(), rings.end(), good[i].name) != rings.end()) c.add(where_of[i], "part of a ring of transfers (" + good[i].from + " -> " + good[i].to + " -> ... -> " + good[i].from + "): not run");
        }
    }
}

// ---- sound: an output that exists, sounds that can be played
void check_sound(Checker& c, const json& root)
{
    if(const json* so = jget(root, "sound")) {
        if(!so->is_object()) c.add("sound", "an object is needed");
        else {
            static const std::set<std::string> known{ "output", "device", "gpio", "gpio_active_low", "gpio_chip", "volume", "mute", "touch", "alarm", "alarm_every_s" };
            for(auto k = so->begin(); k != so->end(); ++k)
                if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add("sound", "unknown key \"" + k.key() + "\"");
            const std::string out = jstr(*so, "output", "auto");
            if(out != "auto" && out != "audio" && out != "gpio" && out != "none") c.add("sound", "output: \"" + out + "\" is not auto, audio, gpio or none");
            if(const json* g = jget(*so, "gpio"); g && (!g->is_number_integer() || g->get<double>() < 0 || g->get<double>() > 511)) c.add("sound", "gpio: the number of a GPIO line (0..511)");
            if(out == "gpio" && !jhas(*so, "gpio")) c.add("sound", "output \"gpio\" needs \"gpio\" (the line of the buzzer)");
            if(const json* v = jget(*so, "volume"); v && (!v->is_number() || v->get<double>() < 0 || v->get<double>() > 100)) c.add("sound", "volume: 0 to 100");
            if(const json* v = jget(*so, "alarm_every_s"); v && (!v->is_number() || v->get<double>() < 0)) c.add("sound", "alarm_every_s: seconds (0 = once)");
            for(const char* key : { "touch", "alarm" }) {
                const json* v = jget(*so, key);
                if(!v || v->is_boolean()) continue;
                if(!v->is_string()) { c.add("sound", std::string(key) + ": the name of a sound, or false"); continue; }
                const std::string n = v->get<std::string>();
                Pcm pcm;
                std::string err;
                if(n.empty() || sound_builtin(n, pcm)) continue;
                if(!sound_file_name_ok(n)) c.add("sound", std::string(key) + ": \"" + n + "\" is no built-in sound (click, beep, alarm) and no .wav file inside the project folder");
                else if(const auto bytes = read_file((c.dir / fs::u8path(n)).generic_u8string(), kSoundFileMax, &err); !bytes) c.add("sound", std::string(key) + ": no file \"" + n + "\" (or larger than 4 MB)");
                else if(!wav_parse(*bytes, pcm, &err)) c.add("sound", std::string(key) + ": \"" + n + "\": " + err);
            }
        }
    }
}

// ---- schedules: when, and what they do (the actions of a screen)
void check_schedules(Checker& c, const json& root)
{
    if(const json* sc = jget(root, "schedules")) {
        if(!sc->is_array()) c.add("schedules", "a list is needed");
        else {
            std::set<std::string> names;
            for(size_t i = 0; i < sc->size(); i++) {
                const json& s = (*sc)[i];
                const std::string where = "schedules[" + std::to_string(i) + "]" + (s.is_object() && s.contains("name") && s["name"].is_string() ? " (" + s["name"].get<std::string>() + ")" : "");
                ScheduleItem item;
                std::string err;
                if(!schedule_parse(s, item, &err)) { c.add(where, err); continue; }
                if(!names.insert(item.name).second) c.add(where, "the name is used twice");
                for(auto k = s.begin(); k != s.end(); ++k) {
                    static const std::set<std::string> known{ "name", "at", "days", "do", "enabled", "catch_up" };
                    if(!k.key().empty() && k.key()[0] != '_' && !known.count(k.key())) c.add(where, "unknown key \"" + k.key() + "\"");
                }
                if(item.once && s.contains("days")) c.add(where, "\"days\" has no meaning for a schedule with a date");
                if(const json* cu = jget(s, "catch_up"); cu && !cu->is_boolean()) c.add(where, "catch_up: true or false");
                if(const json* d = jget(s, "do"); d && d->is_array() && d->empty()) c.add(where, "\"do\" is empty: it does nothing");
                if(item.once && !schedule_next_due(item, static_cast<int64_t>(std::time(nullptr)))) c.add(where, "the date is past: it never runs");
                c.check_actions(where, "do", item.actions);
            }
        }
    }
}

} // namespace check_detail
} // namespace hml
