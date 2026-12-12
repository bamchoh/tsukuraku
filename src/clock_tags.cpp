#include "locale_fmt.hpp"
#include "clock_tags.hpp"
#include <cstdio>
#include <string>
#include "tag.hpp"
#include "lvgl.h"

namespace hml {

namespace {
void set_text(const char* name, const std::string& text)
{
    Tag* t = tags().find(name);
    if(!t) {
        Value v = Value::string(text);
        t = tags().create(name, TagType::String, &v, false, 0, 0);
        return;
    }
    if(t->get().format() != text) t->set_string(text, nullptr);
}
} // namespace

void update_clock_tags(std::time_t now)
{
    std::tm tm{};
#if defined(_WIN32)
    if(localtime_s(&tm, &now) != 0) return;
#else
    if(!localtime_r(&now, &tm)) return;
#endif
    char date[16], time[16];
    std::snprintf(date, sizeof date, "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    std::snprintf(time, sizeof time, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    // (as the operator reads a date: "locale" of project.json. The time of day has one form)
    set_text("sys.date", local_time_text(date));
    set_text("sys.time", time);
    set_text("sys.datetime", local_time_text(std::string(date) + " " + time));
}

namespace { std::time_t s_pinned = 0; }

void pin_clock(std::time_t t) { s_pinned = t; }

std::time_t parse_local_time(const std::string& text)
{
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    char sep = 0;
    const int n = std::sscanf(text.c_str(), "%d-%d-%d%c%d:%d:%d", &y, &mo, &d, &sep, &h, &mi, &s);
    if(n != 3 && n < 6) return -1;
    if(n >= 4 && sep != ' ' && sep != 'T') return -1;
    if(y < 1970 || y > 2999 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60) return -1;
    std::tm tm{};
    tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d; tm.tm_hour = h; tm.tm_min = mi; tm.tm_sec = s; tm.tm_isdst = -1;
    return std::mktime(&tm);
}

void update_idle_tag(uint32_t inactive_ms)
{
    const double s = static_cast<double>(inactive_ms / 1000u);
    Tag* t = tags().find("sys.idle_s");
    if(!t) {
        Value v = Value::number(s, TagType::Int);
        tags().create("sys.idle_s", TagType::Int, &v, false, 0, 0);
        return;
    }
    if(t->get_number() != s) t->set_number(s, nullptr);
}

void poll_clock_tags()
{
    update_clock_tags(s_pinned ? s_pinned : std::time(nullptr));
    // (LVGL's time without input: a touch, a key - what the screen saver and the automatic logout look at too)
    update_idle_tag(lv_is_initialized() && lv_display_get_default() ? lv_display_get_inactive_time(nullptr) : 0);
}

} // namespace hml
