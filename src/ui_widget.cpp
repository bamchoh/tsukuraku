// UI loader, widgets: build_widget() makes the LVGL object for one widget of a screen file - one branch for each
// "type" - and hands it to the bindings, animations, actions and access rules; what every widget has in common
// (size, place, flags, layout) and the plain chart are here too. The larger widgets have files of their own
// (trend_view, alarm_view, meter_view ...).
// (The parts of the UI loader: see ui_internal.hpp.)
#include "ui_internal.hpp"
#include "src/core/lv_obj_event_private.h"     // (lv_hit_test_info_t: the presses a disabled panel holds back)
#include "trend_view.hpp"
#include "bar_chart_view.hpp"
#include "recipe.hpp"
#include "alarm_view.hpp"
#include "badge.hpp"
#include "usability.hpp"
#include "alarm_summary_view.hpp"
#include "log_view.hpp"
#include "meter_view.hpp"
#include "shape_view.hpp"
#include "datetime_view.hpp"
#include "table_view.hpp"
#include "xy_chart_view.hpp"

namespace hml {

namespace {
// The example text of an empty field: the field's own text colour, a third lighter (#730: the theme's grey was 1.9 : 1
// on a white field, 2.3 : 1 on a dark one; this is 4.5 : 1 or more on the theme's own field).
void readable_placeholder(lv_obj_t* ta)
{
    lv_obj_set_style_text_color(ta, lv_obj_get_style_text_color(ta, LV_PART_MAIN), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_opa(ta, 166, LV_PART_TEXTAREA_PLACEHOLDER);
}
// A finger takes a slider at its knob; a thin one is taken 9.4 mm wide, around the bar too (#998: 12 px of a bar were
// too low to press, and 48 px of it a thick beam). The check counts the same: usability.cpp.
void slider_reach(lv_event_t* e)
{
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    const int32_t need = static_cast<int32_t>(std::lround(kFingerMm * lv_display_get_dpi(lv_obj_get_display(obj)) / 25.4));
    const int32_t side = std::min(lv_obj_get_width(obj), lv_obj_get_height(obj));
    lv_obj_set_ext_click_area(obj, std::max<int32_t>(LV_DPX(8), (need - side + 1) / 2));
}
int32_t distance(const lv_area_t& a, const lv_point_t& p)
{
    return std::max(std::max<int32_t>(0, std::max(a.x1 - p.x, p.x - a.x2)), std::max<int32_t>(0, std::max(a.y1 - p.y, p.y - a.y2)));
}
// A touch beside the bar is for what is there, when something is: a button, or another slider that is nearer.
bool beside_slider(lv_obj_t* obj, const lv_point_t& p)
{
    static bool asking = false;                                // (the search below comes to the other sliders' own hit test)
    lv_area_t own;
    lv_obj_get_coords(obj, &own);
    const int32_t far = distance(own, p);
    if(far == 0) return false;
    if(asking) return true;
    lv_obj_t* parent = lv_obj_get_parent(obj);
    for(uint32_t i = 0; parent && i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t* o = lv_obj_get_child(parent, static_cast<int32_t>(i));
        if(o == obj || lv_obj_is_hidden(o)) continue;
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        if(lv_obj_check_type(o, &lv_slider_class)) {
            if(distance(a, p) < far) return true;
            continue;
        }
        lv_point_t at = p;
        asking = true;
        lv_obj_t* hit = lv_indev_search_obj(o, &at);
        asking = false;
        if(!hit) continue;
        lv_obj_get_coords(hit, &a);
        if(a.x1 > own.x1 || a.y1 > own.y1 || a.x2 < own.x2 || a.y2 < own.y2) return true;       // (not a panel the slider lies on)
    }
    return false;
}
} // namespace

// ---------------------------------------------------------------- chart

void Ui::Impl::build_chart(lv_obj_t* chart, const json& w)
{
    std::string type = jstr(w, "chart_type", "line");
    // "scatter": the samples as dots, not joined. (LVGL's scatter type takes an X for every point; the
    // chart gives none, and drew lines from edge to edge.) A line chart with dots and no lines.
    const bool scatter = iequals(type, "scatter");
    lv_chart_set_type(chart, iequals(type, "bar") ? LV_CHART_TYPE_BAR : LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, static_cast<uint32_t>(jnum(w, "points", 50)));
    // min / max may have decimals: a range narrower than 1000 is kept 1000 times finer inside
    // (an LVGL chart holds whole numbers; 3.2 on a 0 .. 6 axis was drawn as 3)
    const double ymin = jnum(w, "min", 0), ymax = jnum(w, "max", 100);
    const double fine = std::fabs(ymax - ymin) < 1000 ? 1000 : 1;
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, static_cast<int32_t>(std::llround(ymin * fine)), static_cast<int32_t>(std::llround(ymax * fine)));
    lv_chart_set_update_mode(chart, iequals(jstr(w, "update_mode", "shift"), "circular") ? LV_CHART_UPDATE_MODE_CIRCULAR : LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_div_line_count(chart, static_cast<uint8_t>(jnum(w, "hdiv", 5)), static_cast<uint8_t>(jnum(w, "vdiv", 8)));
    if(scatter) {
        lv_obj_set_style_width(chart, 6, LV_PART_INDICATOR);
        lv_obj_set_style_height(chart, 6, LV_PART_INDICATOR);
        lv_obj_set_style_line_opa(chart, LV_OPA_TRANSP, LV_PART_ITEMS);
    }
    else if(jbool(w, "no_points", true)) {
        lv_obj_set_style_width(chart, 0, LV_PART_INDICATOR);
        lv_obj_set_style_height(chart, 0, LV_PART_INDICATOR);
    }

    const json* series = jget(w, "series");
    if(!series || !series->is_array()) return;
    auto c = std::make_unique<ChartCtx>();
    c->chart = chart;
    c->fine = fine;
    for(const json& s : *series) {
        std::string tagname = jstr(s, "tag", "");
        Tag* tag = tags().find(tagname);
        if(!tag) { HML_WARN("chart: unknown tag '%s'", tagname.c_str()); continue; }
        lv_color_t col = parse_color(jstr(s, "color", ""), lv_palette_main(LV_PALETTE_BLUE));
        c->series.push_back({ lv_chart_add_series(chart, col, LV_CHART_AXIS_PRIMARY_Y), tag, jnum(s, "scale", 1) });
    }
    if(c->series.empty()) return;
    { std::vector<Tag*> shown; for(const auto& s : c->series) shown.push_back(s.tag); ui_shows_tags(chart, shown); }
    uint32_t sample_ms = static_cast<uint32_t>(jnum(w, "sample_ms", 500));
    c->timer = lv_timer_create(&Impl::on_chart_timer, sample_ms ? sample_ms : 500, c.get());
    c->tick();
    charts.push_back(std::move(c));
}

// ---------------------------------------------------------------- widgets

void Ui::Impl::apply_layout(lv_obj_t* obj, const json& w)
{
    if(auto flex = jstr_opt(w, "flex")) {
        lv_flex_flow_t flow = LV_FLEX_FLOW_ROW;
        if(iequals(*flex, "column")) flow = LV_FLEX_FLOW_COLUMN;
        else if(iequals(*flex, "row_wrap")) flow = LV_FLEX_FLOW_ROW_WRAP;
        else if(iequals(*flex, "column_wrap")) flow = LV_FLEX_FLOW_COLUMN_WRAP;
        else if(iequals(*flex, "row_reverse")) flow = LV_FLEX_FLOW_ROW_REVERSE;
        else if(iequals(*flex, "column_reverse")) flow = LV_FLEX_FLOW_COLUMN_REVERSE;
        lv_obj_set_flex_flow(obj, flow);
        lv_obj_set_flex_align(obj,
                              parse_flex_align(jstr_opt(w, "flex_main"), LV_FLEX_ALIGN_START),
                              parse_flex_align(jstr_opt(w, "flex_cross"), LV_FLEX_ALIGN_START),
                              parse_flex_align(jstr_opt(w, "flex_track"), LV_FLEX_ALIGN_START));
    }
    if(jhas(w, "flex_grow")) lv_obj_set_flex_grow(obj, static_cast<uint8_t>(jnum(w, "flex_grow", 0)));
}

void Ui::Impl::apply_common(lv_obj_t* obj, const json& w)
{
    if(const json* jw = jget(w, "w")) lv_obj_set_width(obj, parse_size(jw, LV_SIZE_CONTENT));
    if(const json* jh = jget(w, "h")) lv_obj_set_height(obj, parse_size(jh, LV_SIZE_CONTENT));
    if(auto align = jstr_opt(w, "align")) lv_obj_set_align(obj, parse_align(*align));
    if(const json* x = jget(w, "x")) lv_obj_set_x(obj, parse_size(x, 0));
    if(const json* y = jget(w, "y")) lv_obj_set_y(obj, parse_size(y, 0));

    if(jbool(w, "hidden", false)) lv_obj_set_hidden(obj, true);
    // the place of the runtime's sign in the header of its own screens (badge.hpp) - not for a project's screen: there
    // the sign is in the corner, open
    if(jbool(w, "__badge_slot", false) && building && building->name.rfind("__", 0) == 0) badge_slot(obj);
    if(jhas(w, "clickable")) {
        if(jbool(w, "clickable", true)) lv_obj_set_clickable(obj, true);
        else lv_obj_set_clickable(obj, false);
    }
    if(jhas(w, "scrollable") && !jbool(w, "scrollable", true)) lv_obj_set_scrollable(obj, false);
    if(auto sb = jstr_opt(w, "scrollbar")) {
        lv_obj_set_scrollbar_mode(obj, iequals(*sb, "off") ? LV_SCROLLBAR_MODE_OFF : iequals(*sb, "on") ? LV_SCROLLBAR_MODE_ON : iequals(*sb, "active") ? LV_SCROLLBAR_MODE_ACTIVE : LV_SCROLLBAR_MODE_AUTO);
    }
    if(jbool(w, "checkable", false)) lv_obj_set_checkable(obj, true);
    if(jbool(w, "checked", false)) lv_obj_add_state(obj, LV_STATE_CHECKED);
    if(jbool(w, "disabled", false)) lv_obj_add_state(obj, LV_STATE_DISABLED);

    apply_layout(obj, w);
    apply_styles(obj, w);
}

void Ui::Impl::build_children(lv_obj_t* parent, const json& w)
{
    const json* children = jget(w, "children");
    if(!children || !children->is_array()) return;
    for(size_t i = 0; i < children->size(); i++) {
        build_path().push_back("/children/" + std::to_string(i));
        build_widget(parent, (*children)[i]);
        build_path().pop_back();
    }
}

lv_obj_t* Ui::Impl::build_widget(lv_obj_t* parent, const json& w)
{
    if(!w.is_object()) return nullptr;
    std::string type = jstr(w, "type", "panel");
    lv_obj_t* obj = nullptr;
    lv_obj_t* text_obj = nullptr;
    Widget wk = Widget::Panel;
    bind_opts = BindOpts{};
    bool data_display = false, numeric_display = false;

    if(iequals(type, "panel") || iequals(type, "container") || iequals(type, "obj")) {
        obj = lv_obj_create(parent);
        // "overflow": N (#487) - the children are drawn up to N px around the panel, and pressed there (LVGL looks for
        // them in the panel's area grown by its extra draw size, lv_indev.c); beyond N they are cut as before. The
        // flag alone does nothing in LVGL 9.6: it needs the extra draw size. Such a panel does not scroll (a scroll
        // would move the children it shows outside; "scroll on focus" would scroll an outside button in).
        // 0: off; else 1 .. 1024 (the nearest is used - schema.js).
        if(const double n = jnum(w, "overflow", 0); n != 0 && !std::isnan(n)) {
            lv_obj_set_overflow_visible(obj, true);
            lv_obj_set_ext_draw_size(obj, static_cast<int32_t>(std::clamp(std::trunc(n), 1.0, 1024.0)));
            lv_obj_refresh_ext_draw_size(obj);
            lv_obj_set_scrollable(obj, false);
        }
    }
    else if(iequals(type, "label")) {
        wk = Widget::Label;
        obj = lv_label_create(parent);
        lv_label_set_text(obj, texts().resolve(jstr(w, "text", "")).c_str());
        if(auto lm = jstr_opt(w, "long_mode")) {
            lv_label_set_long_mode(obj, iequals(*lm, "dots") ? LV_LABEL_LONG_MODE_DOTS : (iequals(*lm, "scroll") || iequals(*lm, "circular")) ? LV_LABEL_LONG_MODE_SCROLL_CIRCULAR : iequals(*lm, "clip") ? LV_LABEL_LONG_MODE_CLIP : LV_LABEL_LONG_MODE_WRAP);
        }
        text_obj = obj;
    }
    else if(iequals(type, "button")) {
        wk = Widget::Button;
        obj = lv_button_create(parent);
        auto text = jstr_opt(w, "text");
        if(text || jhas(w, "bind")) {
            text_obj = lv_label_create(obj);
            lv_label_set_text(text_obj, text ? texts().resolve(*text).c_str() : "");
            lv_obj_center(text_obj);
            if(const json* ls = jget(w, "style_label")) apply_style(text_obj, *ls, LV_PART_MAIN);
        }
    }
    else if(iequals(type, "switch")) {
        wk = Widget::Switch;
        obj = lv_switch_create(parent);
        lv_obj_add_event_cb(obj, tap_only, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(obj, tap_only, LV_EVENT_PRESSING, nullptr);
    }
    else if(iequals(type, "checkbox")) {
        wk = Widget::Checkbox;
        obj = lv_checkbox_create(parent);
        lv_checkbox_set_text(obj, texts().resolve(jstr(w, "text", "")).c_str());
        lv_obj_add_event_cb(obj, tap_only, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(obj, tap_only, LV_EVENT_PRESSING, nullptr);
    }
    else if(iequals(type, "slider")) {
        wk = Widget::Slider;
        obj = lv_slider_create(parent);
        lv_slider_set_range(obj, static_cast<int32_t>(jnum(w, "min", 0)), static_cast<int32_t>(jnum(w, "max", 100)));
        lv_slider_set_value(obj, static_cast<int32_t>(jnum(w, "value", 0)), LV_ANIM_OFF);
        bind_opts.write_on_release = jstr(w, "write_on", "release") != "change";
        lv_obj_add_event_cb(obj, slider_reach, LV_EVENT_SIZE_CHANGED, nullptr);
    }
    else if(iequals(type, "bar")) {
        wk = Widget::Bar;
        obj = lv_bar_create(parent);
        lv_bar_set_range(obj, static_cast<int32_t>(jnum(w, "min", 0)), static_cast<int32_t>(jnum(w, "max", 100)));
        lv_bar_set_value(obj, static_cast<int32_t>(jnum(w, "value", 0)), LV_ANIM_OFF);
    }
    else if(iequals(type, "arc")) {
        wk = Widget::Arc;
        obj = lv_arc_create(parent);
        lv_arc_set_range(obj, static_cast<int32_t>(jnum(w, "min", 0)), static_cast<int32_t>(jnum(w, "max", 100)));
        lv_arc_set_bg_angles(obj, static_cast<lv_value_precise_t>(jnum(w, "start_angle", 135)), static_cast<lv_value_precise_t>(jnum(w, "end_angle", 45)));
        lv_arc_set_rotation(obj, static_cast<int32_t>(jnum(w, "rotation", 0)));
        lv_arc_set_value(obj, static_cast<int32_t>(jnum(w, "value", 0)));
        bind_opts.write_on_release = jstr(w, "write_on", "release") != "change";
        // (LVGL moves an arc at most 720 degrees a second towards the finger: a tap at 50 stopped at 16 - #721. It goes
        // where it is touched; across the gap between its ends it still does not jump, LVGL keeps that apart)
        lv_arc_set_change_rate(obj, 100000);
        if(!jbool(w, "adjustable", true)) {
            lv_obj_set_clickable(obj, false);
            lv_obj_remove_style(obj, nullptr, LV_PART_KNOB);
        }
    }
    else if(iequals(type, "led")) {
        wk = Widget::Led;
        obj = lv_led_create(parent);
        lv_led_set_color(obj, parse_color(jstr(w, "color", ""), lv_palette_main(LV_PALETTE_GREEN)));
        if(jbool(w, "on", false)) lv_led_on(obj); else lv_led_off(obj);
    }
    else if(iequals(type, "dropdown")) {
        wk = Widget::Dropdown;
        obj = lv_dropdown_create(parent);
        lv_dropdown_set_options(obj, join_options(jget(w, "options")).c_str());
        lv_dropdown_set_selected(obj, static_cast<uint32_t>(jnum(w, "selected", 0)));
    }
    else if(iequals(type, "roller")) {
        wk = Widget::Roller;
        obj = lv_roller_create(parent);
        lv_roller_set_options(obj, join_options(jget(w, "options")).c_str(), jbool(w, "infinite", false) ? LV_ROLLER_MODE_INFINITE : LV_ROLLER_MODE_NORMAL);
        lv_roller_set_visible_row_count(obj, static_cast<uint32_t>(jnum(w, "visible_rows", 3)));
        lv_roller_set_selected(obj, static_cast<uint32_t>(jnum(w, "selected", 0)), LV_ANIM_OFF);
    }
    else if(iequals(type, "textarea")) {
        wk = Widget::Textarea;
        obj = lv_textarea_create(parent);
        lv_textarea_set_text(obj, jstr(w, "text", "").c_str());
        if(auto ph = jstr_opt(w, "placeholder")) { lv_textarea_set_placeholder_text(obj, texts().resolve(*ph).c_str()); readable_placeholder(obj); }
        lv_textarea_set_one_line(obj, jbool(w, "one_line", true));
        if(jbool(w, "one_line", true)) lv_obj_set_scroll_dir(obj, LV_DIR_HOR);   // see the data displays below
        lv_textarea_set_password_mode(obj, jbool(w, "password", false));
        if(jhas(w, "max_length")) lv_textarea_set_max_length(obj, static_cast<uint32_t>(jnum(w, "max_length", 0)));
        if(auto acc = jstr_opt(w, "accepted_chars")) {
            owned_strings.push_back(std::make_unique<std::string>(*acc));
            lv_textarea_set_accepted_chars(obj, owned_strings.back()->c_str());
        }
        if(group) lv_group_add_obj(group, obj);
        lv_obj_add_event_cb(obj, track_press, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(obj, track_press, LV_EVENT_PRESSING, nullptr);
        if(building) {
            building->has_input = true;
            for(lv_event_code_t code : { LV_EVENT_FOCUSED, LV_EVENT_CLICKED, LV_EVENT_DEFOCUSED, LV_EVENT_READY, LV_EVENT_CANCEL, LV_EVENT_VALUE_CHANGED }) {
                lv_obj_add_event_cb(obj, &Impl::on_textarea_event, code, building);
            }
        }
        text_obj = obj;
    }
    else if(iequals(type, "numeric_display") || iequals(type, "text_display") || iequals(type, "password_display")) {
        // Data displays: a one-line text box showing a tag; "input": true turns it into an input field
        // that writes on confirmation (keyboard OK / Enter / focus lost) and reverts on cancel.
        wk = Widget::Textarea;
        const bool numeric = iequals(type, "numeric_display");
        const bool password = iequals(type, "password_display");
        data_display = true;
        numeric_display = numeric;
        const bool input = jbool(w, "input", password);       // a password field is for entering one
        obj = lv_textarea_create(parent);
        lv_textarea_set_one_line(obj, jbool(w, "one_line", true));
        // one line of a value: no scrollbar (a stub of it showed at the edge of taller boxes);
        // "scrollbar" in the JSON still sets it
        if(jbool(w, "one_line", true)) lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
        // ... and it scrolls sideways only. A line taller than the box (a big font, a font file with
        // tall lines) would make the field scrollable by a few pixels up and down, and LVGL 9.6 then
        // gives it the drag instead of the list around it.
        if(jbool(w, "one_line", true)) lv_obj_set_scroll_dir(obj, LV_DIR_HOR);
        lv_textarea_set_password_mode(obj, jbool(w, "password", password));
        lv_textarea_set_text(obj, jstr(w, "text", "").c_str());
        if(auto ph = jstr_opt(w, "placeholder")) { lv_textarea_set_placeholder_text(obj, texts().resolve(*ph).c_str()); readable_placeholder(obj); }
        if(jhas(w, "max_length")) lv_textarea_set_max_length(obj, static_cast<uint32_t>(jnum(w, "max_length", 0)));
        std::string accepted = jstr(w, "accepted_chars", numeric ? (display_locale().decimal == ',' ? "0123456789.,-+" : "0123456789.-+") : "");
        if(!accepted.empty()) {
            owned_strings.push_back(std::make_unique<std::string>(accepted));
            lv_textarea_set_accepted_chars(obj, owned_strings.back()->c_str());
            // a text field that takes nothing but what the number pad has gets the number pad
            if(accepted.find_first_not_of("0123456789.-+") == std::string::npos) set_mark(obj, MARK_NUMBER_PAD, true);
        }
        bind_opts.has_natural = true;
        bind_opts.natural = numeric ? BindKind::Value : BindKind::Text;
        bind_opts.natural_two_way = input;
        bind_opts.commit_on_ready = input;
        if(numeric) {
            lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
            set_mark(obj, MARK_NUMBER_PAD, true);            // number pad, see on_textarea_event
            std::string fmt = jstr(w, "format", "");
            if(fmt.empty() && jhas(w, "decimals")) fmt = vformat("%%.%df", static_cast<int>(jnum(w, "decimals", 0)));
            if(fmt.empty()) fmt = "%s";                       // default rendering of the tag type
            std::string unit = jstr(w, "unit", "");            // literal text: "%" must become "%%"
            if(input) set_field_unit(obj, unit);               // (the band of the keyboard shows it beside the number)
            for(size_t pos = 0; (pos = unit.find('%', pos)) != std::string::npos; pos += 2) unit.insert(pos, "%");
            bind_opts.format = fmt + unit;
            if(jhas(w, "min")) bind_opts.vmin = jnum(w, "min", 0);
            if(jhas(w, "max")) bind_opts.vmax = jnum(w, "max", 0);
        }
        if(input) {
            if(group) lv_group_add_obj(group, obj);
            lv_obj_add_event_cb(obj, track_press, LV_EVENT_PRESSED, nullptr);
            lv_obj_add_event_cb(obj, track_press, LV_EVENT_PRESSING, nullptr);
            if(building) {
                building->has_input = true;
                for(lv_event_code_t code : { LV_EVENT_FOCUSED, LV_EVENT_CLICKED, LV_EVENT_DEFOCUSED, LV_EVENT_READY, LV_EVENT_CANCEL, LV_EVENT_VALUE_CHANGED }) {
                    lv_obj_add_event_cb(obj, &Impl::on_textarea_event, code, building);
                }
            }
        }
        else {
            lv_obj_set_clickable(obj, false);
            lv_obj_set_click_focusable(obj, false);
            lv_textarea_set_cursor_click_pos(obj, false);
            lv_obj_set_style_opa(obj, LV_OPA_TRANSP, LV_PART_CURSOR);
        }
        text_obj = obj;
    }
    else if(iequals(type, "image")) {
        wk = Widget::Image;
        const std::string src = jstr(w, "src", "");
        const std::string path = image_path(base_dir, src);
        if(is_gif(src) && !path.empty()) {
            // an animated GIF plays by itself (no zoom / fit / bind for it)
            wk = Widget::Panel;
            obj = lv_gif_create(parent);
            lv_gif_set_src(obj, keep_path(path));
        }
        else {
            obj = lv_image_create(parent);
            if(!path.empty()) lv_image_set_src(obj, keep_path(path));
            // "fit": how the picture fills the widget's w / h (without it: its own size)
            const std::string fit = jstr(w, "fit", "");
            // (a picture that follows a tag: any of its files may be a JPEG / BMP)
            bool plain = own_size_only(src);
            if(const json* b = jget(w, "bind"); b && b->is_object())
                if(const json* sb = jget(*b, "src"); sb && sb->is_object())
                    if(const json* map = jget(*sb, "map"); map && map->is_object())
                        for(auto it = map->begin(); it != map->end(); ++it) if(it.value().is_string() && own_size_only(it.value().get<std::string>())) plain = true;
            if(plain) {
                if(!fit.empty() || jhas(w, "zoom") || jhas(w, "rotation"))
                    HML_WARN("image '%s': fit, zoom and rotation are for PNG only (a JPEG / BMP is shown in its own size)", src.empty() ? "(by tag)" : src.c_str());
            }
            else {
                // the point it turns and grows around, on the picture (also for a rotation / zoom of its "animate")
                if(jhas(w, "pivot_x") || jhas(w, "pivot_y")) lv_image_set_pivot(obj, parse_pivot(jget(w, "pivot_x"), "pivot_x"), parse_pivot(jget(w, "pivot_y"), "pivot_y"));
                if(jhas(w, "zoom")) lv_image_set_scale(obj, static_cast<uint32_t>(jnum(w, "zoom", 1.0) * 256));
                if(jhas(w, "rotation")) lv_image_set_rotation(obj, static_cast<int32_t>(jnum(w, "rotation", 0) * 10));
            }
            if(plain) {}
            else if(iequals(fit, "contain")) lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_CONTAIN);
            else if(iequals(fit, "stretch")) lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_STRETCH);
            else if(iequals(fit, "tile")) lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_TILE);
            else if(iequals(fit, "center")) lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_CENTER);
            else if(!fit.empty()) HML_WARN("image: unknown fit '%s' (contain, stretch, tile, center)", fit.c_str());
        }
    }
    else if(iequals(type, "chart")) {
        wk = Widget::Chart;
        obj = lv_chart_create(parent);
        build_chart(obj, w);
    }
    else if(iequals(type, "comm_badge")) {
        // the place of the runtime's "No connection" / "Not sent" sign on this screen (badge.hpp, #722): an empty box -
        // while something is wrong the symbol is drawn in it and the lines open under it; the corner stays free
        obj = lv_obj_create(parent);
        lv_obj_remove_style_all(obj);
        lv_obj_set_size(obj, 56, 44);
        badge_slot(obj, false);
    }
    else if(iequals(type, "spinner")) {
        wk = Widget::Spinner;
        obj = lv_spinner_create(parent);
        lv_spinner_set_anim_params(obj, static_cast<uint32_t>(jnum(w, "time", 1000)), static_cast<uint32_t>(jnum(w, "angle", 60)));
    }
    else if(iequals(type, "keyboard")) {
        wk = Widget::Keyboard;
        obj = lv_keyboard_create(parent);
        install_keyboard_maps(obj);
        lv_group_remove_obj(obj);                            // pointer-operated: keep it out of the focus group
        lv_obj_remove_state(obj, LV_STATE_FOCUSED);
        lv_obj_set_hidden(obj, true);
        // (it comes up over the screen where it is aligned: not a child of a "flex" screen's flow - there it came after
        // the last widget, below the display, and its OK key was out of reach. Not scrolled with the screen either.)
        lv_obj_set_floating(obj, true);
        lv_obj_remove_event_cb(obj, lv_keyboard_def_event_cb);
        lv_obj_add_event_cb(obj, kb_value_changed, LV_EVENT_VALUE_CHANGED, building);    // (its screen: the band of a refused OK)
        lv_obj_add_event_cb(obj, &Impl::on_keyboard_key, LV_EVENT_VALUE_CHANGED, building);   // (after the key: the band follows)
        lv_obj_set_send_draw_task_events(obj, true);
        lv_obj_add_event_cb(obj, kb_draw, LV_EVENT_DRAW_TASK_ADDED, nullptr);
        lv_obj_set_style_bg_color(obj, lv_color_hex(s_kb_light ? 0xdde3ea : 0x20262e), 0);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(obj, 6, LV_PART_ITEMS);
        lv_obj_set_style_shadow_width(obj, 0, LV_PART_ITEMS);
        lv_obj_add_event_cb(obj, &Impl::on_keyboard_done, LV_EVENT_READY, building);
        lv_obj_add_event_cb(obj, &Impl::on_keyboard_done, LV_EVENT_CANCEL, building);
        if(building) building->keyboard = obj;
    }
    else if(iequals(type, "trend")) {
        obj = build_trend(parent, w);
    }
    else if(iequals(type, "bar_chart")) {
        obj = build_bar_chart(parent, w);
    }
    else if(iequals(type, "recipe_table")) {
        obj = build_recipe_table(parent, w);
    }
    else if(iequals(type, "alarm_list")) {
        obj = build_alarm_list(parent, w);
        if(obj) set_mark(obj, MARK_KEEP_CLEAR, true);
    }
    else if(iequals(type, "log_view")) {
        obj = build_log_view(parent, w);
    }
    else if(iequals(type, "xy_chart")) {
        obj = build_xy_chart(parent, w);
    }
    else if(iequals(type, "table")) {
        obj = build_table_view(parent, w);
    }
    else if(iequals(type, "datetime_input")) {
        wk = Widget::DateTime;
        obj = build_datetime_input(parent, w);
    }
    else if(iequals(type, "meter")) {
        wk = Widget::Meter;
        obj = build_meter(parent, w);
    }
    else if(iequals(type, "alarm_summary")) {
        obj = build_alarm_summary(parent, w);
    }
    else if(iequals(type, "alarm_banner")) {
        obj = build_alarm_banner(parent, w);
        if(obj) set_mark(obj, MARK_KEEP_CLEAR, true);
    }
    else if(iequals(type, "shape")) {
        wk = Widget::Shape;
        obj = build_shape(parent, w);
    }
    else if(iequals(type, "line")) {
        wk = Widget::Line;
        obj = build_vector_line(parent, w);
    }
    else {
        HML_WARN("unknown widget type '%s'", type.c_str());
        return nullptr;
    }

    lv_obj_add_style(obj, &style_disabled, LV_STATE_DISABLED);
    apply_common(obj, w);
    if(data_display && jbool(w, "one_line", true)) {
        // the line in the middle of the box, as the designer draws it (LVGL puts it at the top: in a box
        // 30 px high the number sat low and lost its lower edge, in a tall one it sat high)
        lv_obj_align(lv_textarea_get_label(obj), LV_ALIGN_LEFT_MID, 0, 0);
        // ... and in a box too low for the line and the padding, less padding above and below: the line taller
        // than the inside made LVGL scroll it up to show the cursor, the number lost its top (h 30, a 16 px
        // Japanese font). The designer draws it over the padding, in the middle.
        lv_obj_add_event_cb(obj, [](lv_event_t* e) {
            lv_obj_t* ta = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
            const int32_t line = lv_font_get_line_height(lv_obj_get_style_text_font(ta, LV_PART_MAIN));
            const int32_t inner = lv_obj_get_height(ta) - 2 * lv_obj_get_style_border_width(ta, LV_PART_MAIN);
            const int32_t top = lv_obj_get_style_pad_top(ta, LV_PART_MAIN), bottom = lv_obj_get_style_pad_bottom(ta, LV_PART_MAIN);
            if(inner - top - bottom >= line) return;
            const int32_t pad = std::max<int32_t>(0, (inner - line) / 2);
            lv_obj_set_style_pad_top(ta, pad, LV_PART_MAIN);
            lv_obj_set_style_pad_bottom(ta, pad, LV_PART_MAIN);
            lv_obj_scroll_to_y(ta, 0, LV_ANIM_OFF);
        }, LV_EVENT_SIZE_CHANGED, nullptr);
    }
    if(numeric_display) {
        // digits of one width: a number that counts did shift its digits sideways at each change (a "1" is
        // narrower than an "8"), and a right-aligned field showed it as a jitter (the designer: tabular-nums)
        lv_obj_set_style_text_font(obj, tabular_font(lv_obj_get_style_text_font(obj, LV_PART_MAIN)), LV_PART_MAIN);
    }
    parse_bindings(obj, text_obj, wk, w);
    parse_animate(obj, wk, w);
    parse_actions(obj, w);
    // A disabled panel (enabled / disabled bound, a level the user does not have) is drawn dimmed with
    // all it holds - so what it holds is not pressed either: it looked locked and still worked.
    // (Not on a bare panel with nothing to do: nothing to hold back, and the touch sound tells those
    // apart by their having no event.)
    if(lv_obj_get_class(obj) != &lv_obj_class || lv_obj_get_event_count(obj) > 0) {
        lv_obj_set_adv_hittest(obj, true);
        lv_obj_add_event_cb(obj, [](lv_event_t* e) {
            auto* info = static_cast<lv_hit_test_info_t*>(lv_event_get_param(e));
            for(lv_obj_t* p = lv_obj_get_parent(static_cast<lv_obj_t*>(lv_event_get_target(e))); p; p = lv_obj_get_parent(p))
                if(lv_obj_has_state(p, LV_STATE_DISABLED)) { info->res = false; return; }
            lv_obj_t* o = static_cast<lv_obj_t*>(lv_event_get_target(e));
            if(info->res && lv_obj_check_type(o, &lv_slider_class) && beside_slider(o, *info->point)) info->res = false;
        }, LV_EVENT_HIT_TEST, nullptr);
    }
    parse_access(obj, w);
    // "name": what a scenario presses the widget by (scenario.hpp, Ui::named_widgets) - forgotten when it goes
    if(const std::string n = jstr(w, "name", ""); !n.empty()) {
        widget_names()[obj] = n;
        lv_obj_add_event_cb(obj, [](lv_event_t* e) { widget_names().erase(static_cast<lv_obj_t*>(lv_event_get_current_target(e))); }, LV_EVENT_DELETE, nullptr);
    }
    if(remember_built()) {
        BuiltWidget b{ w, "", building_template() };
        b.w.erase("children");
        for(const std::string& p : build_path()) b.path += p;
        if(built_widgets().emplace(obj, std::move(b)).second)
            lv_obj_add_event_cb(obj, [](lv_event_t* e) { built_widgets().erase(static_cast<lv_obj_t*>(lv_event_get_current_target(e))); }, LV_EVENT_DELETE, nullptr);
    }
    build_children(obj, w);
    return obj;
}

inline namespace ui_detail {
bool& remember_built() { static bool on = false; return on; }
std::unordered_map<lv_obj_t*, BuiltWidget>& built_widgets() { static std::unordered_map<lv_obj_t*, BuiltWidget> m; return m; }
std::vector<std::string>& build_path() { static std::vector<std::string> p; return p; }
bool& building_template() { static bool t = false; return t; }
std::unordered_map<lv_obj_t*, std::string>& widget_names()
{
    static std::unordered_map<lv_obj_t*, std::string> names;
    return names;
}
} // namespace ui_detail

} // namespace hml
