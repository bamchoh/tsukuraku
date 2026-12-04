#include "comm_watch.hpp"
#include <map>
#include <set>
#include "alarm.hpp"
#include "driver.hpp"
#include "system_i18n.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "util.hpp"

namespace hml {
namespace {
bool s_badge_on = true;
lv_obj_t* s_badge = nullptr;
std::string s_text;
std::map<std::string, uint32_t> s_down_since;            // driver name -> since when (ms) it is down
// a driver that is connected: since which connection, how many rounds it had read then, and when that was
struct Up { uint64_t epoch = 0, polls = 0; uint32_t since = 0; };
std::map<std::string, Up> s_up;
std::set<const Tag*> s_no_value;                         // the tags whose device gives no value now (tag_no_value)
std::set<const Tag*> s_no_value_said;                    // ... that the log was told about
std::set<std::string> s_lost;                            // the drivers whose sys.comm.lost.<name> is 1 now

// The driver has been connected long enough to have read everything once: two complete rounds (the first may have been
// under way when the connection was counted), or kNoValueMs for one that does not read in rounds.
bool settled(const Driver& d, uint32_t now)
{
    if(d.link_state() != 1) { s_up.erase(d.name()); return false; }
    auto it = s_up.find(d.name());
    if(it == s_up.end() || it->second.epoch != d.link_epoch()) {
        s_up[d.name()] = Up{ d.link_epoch(), d.link_polls(), now };
        return false;
    }
    return d.link_polls_cyclically() ? d.link_polls() >= it->second.polls + 2 : now - it->second.since >= kNoValueMs;
}

void set_tag(const char* name, const Value& v)
{
    Tag* t = tags().find(name);
    if(!t) { tags().create(name, v.type, &v, false, 0, 0); return; }
    if(t->get().format() != v.format()) t->set(v, nullptr);
}

void show(const std::string& text)
{
    if(text == s_text && (s_badge != nullptr) == !text.empty()) return;
    s_text = text;
    if(text.empty() || !s_badge_on) {
        if(s_badge) { lv_obj_delete(s_badge); s_badge = nullptr; }
        return;
    }
    if(!s_badge) {
        s_badge = lv_label_create(lv_layer_top());
        lv_obj_remove_flag(s_badge, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(s_badge, lv_palette_main(LV_PALETTE_RED), 0);
        lv_obj_set_style_bg_opa(s_badge, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(s_badge, lv_color_white(), 0);
        lv_obj_set_style_pad_hor(s_badge, 8, 0);
        lv_obj_set_style_pad_ver(s_badge, 4, 0);
        lv_obj_set_style_radius(s_badge, 4, 0);
        lv_label_set_long_mode(s_badge, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_max_width(s_badge, lv_pct(60), 0);
        lv_obj_set_width(s_badge, LV_SIZE_CONTENT);
        lv_obj_align(s_badge, LV_ALIGN_TOP_RIGHT, -4, 4);
    }
    lv_label_set_text(s_badge, text.c_str());
    lv_obj_move_foreground(s_badge);
}
} // namespace

void comm_watch_configure(const json* comm_warning)
{
    s_badge_on = !(comm_warning && comm_warning->is_boolean() && !comm_warning->get<bool>());
    s_down_since.clear();
    s_up.clear();
    s_no_value.clear();
    s_no_value_said.clear();
    s_lost.clear();
    set_tag("sys.comm.down", Value::number(0, TagType::Int));
    set_tag("sys.comm.drivers", Value::string(""));
    set_tag("sys.comm.no_value", Value::number(0, TagType::Int));
    set_tag("sys.comm.no_value_tags", Value::string(""));
    if(s_badge) { lv_obj_delete(s_badge); s_badge = nullptr; }
    s_text.clear();
}

void comm_watch_poll(uint32_t now)
{
    std::string names;
    int down = 0;
    std::map<std::string, std::pair<bool, bool>> state;     // driver -> connected, settled
    // sys.comm.lost.<driver>: not connected now - without the grace time: the "No connection" alarm of the driver
    // (alarm.hpp) watches it and has its own delays. A driver that is gone (System > Drivers) has lost nothing.
    std::set<std::string> lost;
    for(Driver* d : drivers().all()) if(d->link_state() == 0) lost.insert(d->name());
    for(const std::string& n : lost) if(!s_lost.count(n) || !tags().find(kCommLostTagPrefix + n)) set_tag((kCommLostTagPrefix + n).c_str(), Value::number(1, TagType::Bool));
    for(const std::string& n : s_lost) if(!lost.count(n)) set_tag((kCommLostTagPrefix + n).c_str(), Value::number(0, TagType::Bool));
    s_lost = std::move(lost);
    for(Driver* d : drivers().all()) {
        state[d->name()] = { d->link_state() == 1, settled(*d, now) };
        if(d->link_state() != 0) { s_down_since.erase(d->name()); continue; }
        auto it = s_down_since.emplace(d->name(), now).first;
        if(now - it->second < kCommGraceMs) continue;          // (connecting at the start, a short drop)
        down++;
        names += (names.empty() ? "" : ", ") + d->name();
    }
    set_tag("sys.comm.down", Value::number(down, TagType::Int));
    set_tag("sys.comm.drivers", Value::string(names));
    // The tags a connected device gives no value for: the read is refused (the driver says so), or nothing has come
    // although everything was read (an address the PLC does not have). They held their initial value, shown as good.
    std::set<const Tag*> none;
    std::string none_names;
    for(const Tag* t : tags().all()) {
        if(t->device_driver().empty()) continue;
        const auto st = state.find(t->device_driver());
        if(st == state.end() || !st->second.first) continue;                       // (not connected: said as such)
        if(!t->device_refused() && !(t->waiting_for_device() && st->second.second)) continue;
        none.insert(t);
        if(none.size() <= 3) none_names += (none_names.empty() ? "" : ", ") + t->name();
        if(s_no_value_said.insert(t).second)
            HML_WARN("tag '%s' (driver '%s'): the device gives no value for it (the address is refused, or nothing was read) - "
                     "it is shown greyed, and alarms on it are not checked", t->name().c_str(), t->device_driver().c_str());
    }
    for(auto it = s_no_value_said.begin(); it != s_no_value_said.end();) {
        if(none.count(*it)) { ++it; continue; }
        if(!tag_device_offline(**it)) HML_INFO("tag '%s': the device gives its value again", (*it)->name().c_str());
        it = s_no_value_said.erase(it);
    }
    if(none.size() > 3) none_names += vformat(" (+%d)", static_cast<int>(none.size() - 3));
    s_no_value = std::move(none);
    set_tag("sys.comm.no_value", Value::number(static_cast<double>(s_no_value.size()), TagType::Int));
    set_tag("sys.comm.no_value_tags", Value::string(none_names));
    const size_t unchecked = alarms().watch_unchecked([](const Tag& t) { return s_no_value.count(&t) > 0; });

    std::string text;
    auto part = [&](const std::string& p) { text += (text.empty() ? std::string(LV_SYMBOL_WARNING " ") : std::string("   ")) + p; };
    if(down) part(sys_text("No connection") + ": " + names);
    if(!s_no_value.empty()) part(sys_text("No value") + ": " + none_names);
    if(unchecked) part(sys_text("Alarms not checked") + vformat(": %d", static_cast<int>(unchecked)));
    show(text);
    ui().show_stale([](const Tag& t) { return tag_device_offline(t) || s_no_value.count(&t) > 0; });
}

bool tag_no_value(const Tag& t) { return s_no_value.count(&t) > 0; }

void comm_watch_start()
{
    lv_timer_create([](lv_timer_t*) { comm_watch_poll(millis()); }, 500, nullptr);
}

std::string comm_watch_text() { return s_text; }

} // namespace hml
