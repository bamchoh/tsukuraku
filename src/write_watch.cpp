#include "write_watch.hpp"
#include <algorithm>
#include "badge.hpp"
#include "driver.hpp"
#include "system_i18n.hpp"
#include "util.hpp"

namespace hml {
namespace {
std::string s_text;

const char* why_text(WriteProblem w)
{
    switch(w) {
        case WriteProblem::Refused: return "refused by the device";
        case WriteProblem::NoAnswer: return "no answer";
        case WriteProblem::DoesNotFit: return "does not fit the address";
        case WriteProblem::NotAllowed: return "not in write_ranges";
        case WriteProblem::QueueFull: return "too many writes waiting";
        default: return "no connection";
    }
}

// "a, b, c ..." - what fits a corner of the screen
std::string some(const std::vector<std::string>& names)
{
    std::string out;
    for(size_t i = 0; i < names.size(); i++) {
        if(i == 3) { out += " ..."; break; }
        out += (i ? ", " : "") + names[i];
    }
    return out;
}
} // namespace

void write_watch_poll(uint32_t now)
{
    std::vector<std::string> kept, lost;
    std::vector<std::string> kept_names;
    for(Driver* d : drivers().all()) {
        // (one the device refuses says so: it is not the connection that is waited for)
        const std::vector<std::string> refused = d->kept_refused();
        for(const std::string& t : d->kept_writes()) {
            kept_names.push_back(t);
            kept.push_back(std::find(refused.begin(), refused.end(), t) == refused.end() ? t : t + " (" + sys_text(why_text(WriteProblem::Refused)) + ")");
        }
    }
    const std::vector<WriteNotice> notices = write_notices(now, kWriteNoticeMs);
    for(auto n = notices.rbegin(); n != notices.rend(); ++n) lost.push_back(n->tag + " (" + sys_text(why_text(n->why)) + ")");     // (the newest first)
    // the sign in the corner (badge.hpp): a line for each kind; a write that is lost again is a new problem
    std::vector<BadgeLine> lines;
    std::vector<std::string> problems;
    const std::string mark = LV_SYMBOL_WARNING " ";
    for(const std::string& t : kept_names) problems.push_back("kept:" + t);
    for(const WriteNotice& n : notices) problems.push_back(vformat("lost:%s:%u", n.tag.c_str(), static_cast<unsigned>(n.at)));
    if(!kept.empty()) lines.push_back({ mark + sys_text("Release waiting to be sent") + ": " + some(kept), "" });
    if(!lost.empty()) lines.push_back({ mark + sys_text("Not sent") + ": " + some(lost), "" });
    s_text.clear();
    for(BadgeLine& l : lines) {
        l.quiet = l.text;
        s_text += (s_text.empty() ? "" : "\n") + l.text.substr(s_text.empty() ? 0 : mark.size());
    }
    badge_set(BadgeSource::Write, std::move(lines), problems, now);
}

void write_watch_start()
{
    lv_timer_create([](lv_timer_t*) { write_watch_poll(millis()); }, 250, nullptr);
}

std::string write_watch_text() { return s_text; }

void write_watch_reset()
{
    write_notices_clear();
    badge_reset();
    s_text.clear();
}

} // namespace hml
