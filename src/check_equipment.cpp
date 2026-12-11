// `hml_runtime --check`, the equipment of a project ("equipment", issue #491 stage 3): which tags and screens belong to
// which machine. Names only: the runtime does not read it. What cannot be (no id, an id twice, a tag or a screen that
// does not exist, a value of the wrong kind) is a problem; the rest is advice (check_connect.cpp gathers what the
// screens show and calls this):
//   - a tag of a piece of equipment that no screen shows (a fault tag the "tag" of an alarm names counts as used)
//   - a screen of a piece of equipment that does not show its "running" tag
//   - a "fault" tag that no alarm watches ("tag" of an alarm; its "equipment" is a text shown, not an id: not compared)
// The designer's problem list says the same in the same words (tools/designer/renderer/js/model_connect.js).
#include "check_internal.hpp"
#include "json_safe.hpp"

namespace hml {
inline namespace check_detail {
// "equipment" (stage 3): what cannot be is a problem, the rest advice (see the top of this file). watched: the tags the
// alarms watch. shown_on: screen -> the tags its widgets show; shown_by_code: a script may show the tag (its name, or a
// part of a name it builds).
void check_equipment(Checker& c, const json& equipment, const std::set<std::string>& watched,
                     const std::map<std::string, std::set<std::string>>& shown_on, const std::function<bool(const std::string&)>& shown_by_code)
{
    const json* list = &equipment;
    if(!list->is_array()) { c.add("equipment", "a list of { \"id\", \"name\", \"screens\", \"tags\" }"); return; }
    std::map<std::string, size_t> ids;
    for(size_t i = 0; i < list->size(); i++) {
        const json& e = (*list)[i];
        std::string where = "equipment[" + std::to_string(i) + "]";
        if(!e.is_object()) { c.add(where, "an object { \"id\", \"name\", \"screens\", \"tags\" }"); continue; }
        const std::string id = jstr(e, "id", "");
        if(!id.empty()) where += " (" + id + ")";
        c.unknown_keys(where, e, "equipment");
        const json* idv = jget(e, "id");
        if(!idv || !idv->is_string() || id.empty()) c.add(where, "no \"id\" (letters, digits and _, not the id of other equipment)");
        else if(!std::all_of(id.begin(), id.end(), [](char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_'; }))
            c.add(where, "id \"" + id + "\": letters, digits and _ only (the name shown goes in \"name\")");
        else if(auto [it, fresh] = ids.emplace(id, i); !fresh) c.add(where, "id \"" + id + "\" is also the id of equipment[" + std::to_string(it->second) + "]");
        if(const json* n = jget(e, "name"); n && !n->is_string()) c.add(where, "\"name\" is a text");
        const std::string who = "equipment \"" + (id.empty() ? std::to_string(i) : id) + "\"";

        // its tags: role -> tag (fault: one or a list)
        std::vector<std::pair<std::string, std::string>> roles;    // role, tag (those that exist)
        std::string running;
        if(const json* tg = jget(e, "tags")) {
            if(!tg->is_object()) c.add(where, "\"tags\" is an object { \"role\": \"tag name\" } (\"fault\" may be a list of tag names)");
            else for(auto it = tg->begin(); it != tg->end(); ++it) {
                const std::string& role = it.key();
                std::vector<const json*> names;
                if(role == "fault" && it.value().is_array()) for(const json& x : it.value()) names.push_back(&x);
                else names.push_back(&it.value());
                if(role != "fault" && !it.value().is_string()) { c.add(where, "tags: " + role + ": a tag name"); continue; }
                if(role == "fault" && !it.value().is_string() && !it.value().is_array()) { c.add(where, "tags: fault: a tag name or a list of tag names"); continue; }
                for(const json* x : names) {
                    if(!x->is_string() || x->get_ref<const std::string&>().empty()) { c.add(where, "tags: " + role + ": a tag name"); continue; }
                    const std::string& t = x->get_ref<const std::string&>();
                    if(!c.tag_ok(t, where, "tags: " + role)) { c.add(where, "tags: " + role + ": unknown tag \"" + t + "\""); continue; }
                    roles.emplace_back(role, t);
                    if(role == "running") running = t;
                }
            }
        }
        // its screens
        std::vector<std::string> screens;
        if(const json* sc = jget(e, "screens")) {
            if(!sc->is_array()) c.add(where, "\"screens\" is a list of screen names");
            else for(const json& x : *sc) {
                if(!x.is_string()) { c.add(where, "screens: a screen name"); continue; }
                const std::string& s = x.get_ref<const std::string&>();
                if(!c.screens.count(s)) c.add(where, "screens: unknown screen \"" + s + "\"");
                else screens.push_back(s);
            }
        }

        // ---- advice
        auto on = [&](const std::string& screen, const std::string& t) {
            auto it = shown_on.find(screen);
            return (it != shown_on.end() && it->second.count(t)) || shown_by_code(t);
        };
        std::set<std::string> said;
        for(const auto& [role, t] : roles) {
            if(t.rfind("sys.", 0) == 0 || !said.insert(t).second) continue;
            if(role == "fault" && watched.count(t)) continue;      // used by an alarm: a fault may be told by its alarm alone (not "shown on a screen")
            bool anywhere = shown_by_code(t);
            for(const auto& s : shown_on) if(s.second.count(t)) anywhere = true;
            if(!anywhere) c.advise(where, who + ": tag \"" + t + "\" (" + role + ") is shown on no screen - show it, or take it out of \"tags\"");
        }
        if(!running.empty() && running.rfind("sys.", 0) != 0)
            for(const std::string& s : screens)
                if(!on(s, running)) c.advise(where, who + ": screen \"" + s + "\" does not show its running tag \"" + running + "\" - show it there, or take the screen out of \"screens\"");
        for(const auto& [role, t] : roles)
            if(role == "fault" && !watched.count(t))
                c.advise(where, who + ": no alarm watches its fault tag \"" + t + "\" - add an alarm with \"tag\": \"" + t + "\"");
    }
}

} // namespace check_detail
} // namespace hml
