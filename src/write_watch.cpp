#include "write_watch.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "system_i18n.hpp"
#include "util.hpp"

namespace hml {
namespace {
lv_obj_t* s_badge = nullptr;
std::string s_text;
bool s_under = false;                 // the badge is drawn under the one of comm_watch

void show(const std::string& text)
{
    const bool under = !comm_watch_text().empty();
    if(text == s_text && under == s_under && (s_badge != nullptr) == !text.empty()) return;
    s_text = text;
    s_under = under;
    if(text.empty()) {
        if(s_badge) { lv_obj_delete(s_badge); s_badge = nullptr; }
        return;
    }
    if(!s_badge) {
        s_badge = lv_label_create(lv_layer_top());
        lv_obj_remove_flag(s_badge, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(s_badge, lv_palette_darken(LV_PALETTE_ORANGE, 3), 0);
        lv_obj_set_style_bg_opa(s_badge, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(s_badge, lv_color_white(), 0);
        lv_obj_set_style_pad_hor(s_badge, 8, 0);
        lv_obj_set_style_pad_ver(s_badge, 4, 0);
        lv_obj_set_style_radius(s_badge, 4, 0);
        lv_obj_set_style_max_width(s_badge, lv_pct(60), 0);
        lv_obj_set_width(s_badge, LV_SIZE_CONTENT);
    }
    lv_label_set_text(s_badge, text.c_str());
    // under "No connection" when that is shown: one line of text and its padding
    const int32_t line = lv_font_get_line_height(lv_obj_get_style_text_font(s_badge, LV_PART_MAIN)) + 8;
    lv_obj_align(s_badge, LV_ALIGN_TOP_RIGHT, -4, under ? 4 + line + 4 : 4);
    lv_obj_move_foreground(s_badge);
}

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
    for(Driver* d : drivers().all())
        for(const std::string& t : d->kept_writes()) kept.push_back(t);
    const std::vector<WriteNotice> notices = write_notices(now, kWriteNoticeMs);
    for(auto n = notices.rbegin(); n != notices.rend(); ++n) lost.push_back(n->tag + " (" + sys_text(why_text(n->why)) + ")");     // (the newest first)
    std::string text;
    if(!kept.empty()) text = std::string(LV_SYMBOL_WARNING " ") + sys_text("Release waiting to be sent") + ": " + some(kept);
    if(!lost.empty()) text += (text.empty() ? std::string(LV_SYMBOL_WARNING " ") : std::string("\n")) + sys_text("Not sent") + ": " + some(lost);
    show(text);
}

void write_watch_start()
{
    lv_timer_create([](lv_timer_t*) { write_watch_poll(millis()); }, 250, nullptr);
}

std::string write_watch_text() { return s_text; }

void write_watch_reset()
{
    write_notices_clear();
    if(s_badge) { lv_obj_delete(s_badge); s_badge = nullptr; }
    s_text.clear();
}

} // namespace hml
