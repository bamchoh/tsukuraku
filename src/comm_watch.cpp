#include "comm_watch.hpp"
#include <map>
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
    set_tag("sys.comm.down", Value::number(0, TagType::Int));
    set_tag("sys.comm.drivers", Value::string(""));
    if(s_badge) { lv_obj_delete(s_badge); s_badge = nullptr; }
    s_text.clear();
}

void comm_watch_poll(uint32_t now)
{
    std::string names;
    int down = 0;
    for(Driver* d : drivers().all()) {
        if(d->link_state() != 0) { s_down_since.erase(d->name()); continue; }
        auto it = s_down_since.emplace(d->name(), now).first;
        if(now - it->second < kCommGraceMs) continue;          // (connecting at the start, a short drop)
        down++;
        names += (names.empty() ? "" : ", ") + d->name();
    }
    set_tag("sys.comm.down", Value::number(down, TagType::Int));
    set_tag("sys.comm.drivers", Value::string(names));
    show(down ? std::string(LV_SYMBOL_WARNING " ") + sys_text("No connection") + ": " + names : std::string());
    ui().show_stale([](const Tag& t) { return tag_device_offline(t); });
}

void comm_watch_start()
{
    lv_timer_create([](lv_timer_t*) { comm_watch_poll(millis()); }, 500, nullptr);
}

std::string comm_watch_text() { return s_text; }

} // namespace hml
