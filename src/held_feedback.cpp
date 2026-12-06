// "held_feedback" of a held button: see held_feedback.hpp
#include "held_feedback.hpp"
#include <algorithm>
#include <map>
#include "system_i18n.hpp"
#include "util.hpp"

namespace hml {

std::optional<HeldFeedback> parse_held_feedback(const json& v)
{
    HeldFeedback f;
    if(v.is_string()) f.tag = v.get<std::string>();
    else if(v.is_object()) {
        f.tag = jstr(v, "tag", "");
        f.after_ms = static_cast<uint32_t>(std::clamp(jnum(v, "after_ms", kHeldFeedbackMs), 0.0, 3600000.0));
        f.enabled = jbool(v, "enabled", true);
    }
    else return std::nullopt;                       // false (off), or nothing it could be
    if(f.tag.empty()) return std::nullopt;
    return f;
}

namespace {
constexpr const char* kMessage = "%s is ON while nobody holds the button";
}

std::string held_feedback_message(const std::string& tag) { return vformat(sys_text(kMessage).c_str(), tag.c_str()); }
std::string held_feedback_message_in(const std::string& lang, const std::string& tag) { return vformat(sys_text_in(lang, kMessage).c_str(), tag.c_str()); }

json held_feedback_alarm_items(const std::vector<HeldFeedback>& uses)
{
    // one alarm per tag, in the order the tags are first named; the shortest delay of the widgets that switch it on
    std::vector<std::string> order;
    std::map<std::string, uint32_t> after;
    for(const HeldFeedback& u : uses) {
        if(!u.enabled) continue;
        auto it = after.find(u.tag);
        if(it == after.end()) { after[u.tag] = u.after_ms; order.push_back(u.tag); }
        else it->second = std::min(it->second, u.after_ms);
    }
    json out = json::array();
    for(const std::string& tag : order)
        out.push_back(json{ { "name", kHeldAlarmPrefix + tag }, { "tag", tag }, { "message", held_feedback_message(tag) },
                            { "severity", "critical" }, { "delay_ms", after[tag] } });
    return out;
}

} // namespace hml
