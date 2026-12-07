#include "write_watch.hpp"
#include "badge.hpp"
#include "driver.hpp"
#include "system_i18n.hpp"
#include "util.hpp"

namespace hml {
namespace {
std::string s_text;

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
    std::vector<std::string> lost;
    const std::vector<WriteNotice> notices = write_notices(now, kWriteNoticeMs);
    // (an OFF that did not arrive first - it stays until the tag is written, and is not the one cut off by " ..." -
    // then the newest first)
    for(const bool lasting : { true, false })
        for(auto n = notices.rbegin(); n != notices.rend(); ++n)
            if(n->lasting == lasting) lost.push_back(n->tag + " (" + sys_text(write_problem_text(n->why)) + ")");
    // the sign in the corner (badge.hpp): a line for each kind; a write that is lost again is a new problem
    std::vector<BadgeLine> lines;
    std::vector<std::string> problems;
    const std::string mark = LV_SYMBOL_WARNING " ";
    for(const WriteNotice& n : notices) problems.push_back(vformat("lost:%s:%u", n.tag.c_str(), static_cast<unsigned>(n.at)));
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
