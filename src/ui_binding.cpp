// UI loader, bindings: what a tag does to a widget (text, value, checked, visible, colours, options ...) and what a
// widget writes back, the conditions ("eq", "gt" ...), the range of a number field, and "animate".
// (The parts of the UI loader: see ui_internal.hpp.)
#include "ui_internal.hpp"
#include "driver.hpp"
#include "meter_view.hpp"
#include "shape_view.hpp"
#include "write_tag.hpp"
#include "src/widgets/roller/lv_roller_private.h"   // the mode of a roller (its options are set again with it)

namespace hml {
inline namespace ui_detail {

static bool compare_numbers(Cmp cmp, double a, double b)
{
    switch(cmp) {
        case Cmp::Eq: return a == b;
        case Cmp::Ne: return a != b;
        case Cmp::Gt: return a > b;
        case Cmp::Lt: return a < b;
        case Cmp::Ge: return a >= b;
        case Cmp::Le: return a <= b;
        default: return false;
    }
}

static bool compare_strings(Cmp cmp, const std::string& a, const std::string& b)
{
    return (cmp == Cmp::Eq) ? a == b : (cmp == Cmp::Ne) ? a != b : false;
}

bool Binding::condition(const Value& v) const
{
    bool r;
    if(cmp == Cmp::None) r = v.truthy();
    else if(cmp_tag) {
        Value other = cmp_tag->get();
        if(v.is_string() && other.is_string()) r = compare_strings(cmp, v.str, other.str);
        else r = compare_numbers(cmp, v.as_number(), other.as_number());
    }
    else if(cmp_is_str) r = compare_strings(cmp, v.is_string() ? v.str : std::string(), cmp_str);
    else r = compare_numbers(cmp, v.as_number(), cmp_num);
    return invert ? !r : r;
}

std::optional<lv_color_t> Binding::map_color(const Value& v) const
{
    if(const std::optional<lv_color_t>* c = color_map.find(v)) return *c;
    return std::nullopt;
}

void Binding::apply_value(double n)
{
    int32_t iv = static_cast<int32_t>(std::llround(n * scale + offset));
    switch(wk) {
        case Widget::Slider:   lv_slider_set_value(obj, iv, LV_ANIM_OFF); break;
        case Widget::Bar:      lv_bar_set_value(obj, iv, LV_ANIM_ON); break;
        case Widget::Arc:      lv_arc_set_value(obj, iv); break;
        case Widget::Meter:    meter_set_value(obj, n * scale + offset); break;
        case Widget::Shape:    shape_set_value(obj, n * scale + offset); break;
        case Widget::Dropdown: {
            // (a value that is none of the options is not shown as one of them: "? (7)" on the button)
            const double want = std::round(n * scale + offset);
            unknown = !(want >= 0 && want < lv_dropdown_get_option_count(obj));
            if(unknown) { unknown_text = "? (" + number_text(want) + ")"; lv_dropdown_set_text(obj, unknown_text.c_str()); }
            else { lv_dropdown_set_text(obj, nullptr); lv_dropdown_set_selected(obj, static_cast<uint32_t>(iv)); }
            break;
        }
        case Widget::Roller: {
            const double want = std::round(n * scale + offset);
            const lv_roller_mode_t mode = reinterpret_cast<lv_roller_t*>(obj)->mode;
            // the options of the project: the first `count` lines (an "infinite" roller holds its list several times
            // over), without the "? (..)" entry at their end
            const uint32_t count = lv_roller_get_option_count(obj) - (unknown ? 1 : 0);
            std::string opts = lv_roller_get_options(obj);
            size_t end = 0;
            for(uint32_t k = 0; k < count && end != std::string::npos; k++) end = opts.find('\n', end + (k ? 1 : 0));
            if(count == 0) opts.clear();
            else if(end != std::string::npos) opts.resize(end);
            const bool was = unknown;
            unknown = !(want >= 0 && want < count);
            if(unknown) {
                unknown_text = "? (" + number_text(want) + ")";
                lv_roller_set_options(obj, (opts.empty() ? unknown_text : opts + "\n" + unknown_text).c_str(), mode);
                lv_roller_set_selected(obj, opts.empty() ? 0 : count, LV_ANIM_OFF);
            }
            else {
                if(was) lv_roller_set_options(obj, opts.c_str(), mode);
                lv_roller_set_selected(obj, static_cast<uint32_t>(iv), LV_ANIM_OFF);
            }
            break;
        }
        case Widget::Led:      lv_led_set_brightness(obj, static_cast<uint8_t>(iv < 0 ? 0 : iv > 255 ? 255 : iv)); break;
        default: {
            // (an int tag that is shown as it is: a whole number, every digit - "1e+06" was shown for 1000000)
            const bool whole = tag && tag->type() == TagType::Int && scale == 1 && offset == 0;
            std::string text = local_number_text(Value::number(n * scale + offset, whole ? TagType::Int : TagType::Float).shown(format));
            if(wk == Widget::Textarea) ta_show(obj, text);
            else if(wk == Widget::Checkbox) lv_checkbox_set_text(obj, text.c_str());
            else if(lv_obj_check_type(obj, &lv_label_class)) lv_label_set_text(obj, text.c_str());   // (nothing else has a text)
            break;
        }
    }
}

void Binding::on_tag_changed(const Value& v, const void* source)
{
    if(source == this) return;   // our own write echoed back
    TagEcho echo;                // (what the widget tells while it is set is not a command for the device: tag.hpp)
    switch(kind) {
        case BindKind::Text: {
            // "scale" / "offset" apply to a shown number too (they did only to widget values: a text
            // binding with "scale": 10 showed the tag as it was); a map still looks at the tag's value
            const bool scaled = (scale != 1 || offset != 0) && (v.type == TagType::Float || v.type == TagType::Int);
            const Value shown = scaled ? Value::number(v.as_number() * scale + offset) : v;
            std::string text = shown.shown(format);
            if(shown.type == TagType::Float || (shown.type == TagType::Int && !format.empty())) text = local_number_text(text);   // (a number: its decimal sign)
            if(!text_map.empty() && wk != Widget::Image && wk != Widget::Textarea) {
                if(const std::string* t = text_map.find(v)) text = *t;
            }
            if(wk == Widget::Textarea) ta_show(obj, text);
            else if(wk == Widget::Checkbox) lv_checkbox_set_text(obj, text.c_str());
            else if(wk == Widget::Image) {
                // the file: by the map (value -> file), else the tag's text; inside the project folder.
                // (a text that starts with "A:" is taken as it is, as before)
                std::string file = text;
                if(has_src_map) {
                    file = default_src;
                    const double n = v.is_string() ? std::atof(v.str.c_str()) : v.num;
                    for(const auto& [key, f] : src_map) if(key == n) { file = f; break; }
                }
                if(file.rfind("A:", 0) == 0) lv_image_set_src(obj, keep_path(file));
                else {
                    const std::string path = image_path(base_dir, file);
                    if(path.empty()) lv_obj_set_hidden(obj, true);          // nothing to show for this value
                    else { lv_image_set_src(obj, keep_path(path)); lv_obj_set_hidden(obj, false); }
                }
            }
            else if(lv_obj_check_type(obj, &lv_label_class)) lv_label_set_text(obj, text.c_str());   // (nothing else has a text)
            break;
        }
        case BindKind::Value:
            apply_value(v.as_number());
            break;
        case BindKind::Checked: {
            bool on = condition(v);
            if(wk == Widget::Led) { if(on) lv_led_on(obj); else lv_led_off(obj); }
            else if(on) lv_obj_add_state(obj, LV_STATE_CHECKED);
            else lv_obj_remove_state(obj, LV_STATE_CHECKED);
            break;
        }
        case BindKind::Visible:
            if(condition(v)) lv_obj_set_hidden(obj, false);
            else lv_obj_set_hidden(obj, true);
            break;
        case BindKind::Enabled:
            if(condition(v)) lv_obj_remove_state(obj, LV_STATE_DISABLED);
            else lv_obj_add_state(obj, LV_STATE_DISABLED);
            break;
        // A value the map does not know, and no "default": the widget's own colour - it kept the colour of the value
        // before, a known state for an unknown value (review 5, SAF9).
        case BindKind::BgColor:
            put_color(LV_STYLE_BG_COLOR, LV_STYLE_BG_OPA, map_color(v));
            stale_colours_changed(obj);
            break;
        case BindKind::TextColor:
            put_color(LV_STYLE_TEXT_COLOR, LV_STYLE_PROP_INV, map_color(v));
            stale_colours_changed(obj);
            break;
        case BindKind::BorderColor:
            // (the width comes from the style: a widget without a border shows nothing)
            put_color(LV_STYLE_BORDER_COLOR, LV_STYLE_BORDER_OPA, map_color(v));
            break;
        case BindKind::ImageRecolor:
            put_color(LV_STYLE_IMAGE_RECOLOR, LV_STYLE_IMAGE_RECOLOR_OPA, map_color(v));
            break;
        case BindKind::Fill:
        case BindKind::Stroke: {
            if(color_map.empty()) break;                                    // (no map: nothing was set)
            // not in the map: the shape's own colour; "none" in it: no paint, as "fill": "none" (the designer draws it so)
            const std::optional<lv_color_t>* c = color_map.find(v);
            (kind == BindKind::Fill ? shape_set_fill : shape_set_stroke)(obj, c ? *c : std::nullopt, c && !*c);
            break;
        }
        case BindKind::Anim:
            if(anim) { anim->cond = condition(v); anim->update(); }
            break;
        // The place or the turn of a widget by a value (#689): px (x / y, as the widget's own keys) or degrees (rotation,
        // round the widget's pivot), tag * scale + offset. A value that is no number leaves the widget where it is.
        case BindKind::X: case BindKind::Y: case BindKind::Rotation: {
            const double n = v.as_number() * scale + offset;
            if(!std::isfinite(n)) break;
            if(kind == BindKind::Rotation) {
                // (LVGL takes tenths of a degree; turns past one round are the same turn, kept small)
                const int32_t r = static_cast<int32_t>(std::lround(std::fmod(n, 360.0) * 10));
                if(wk == Widget::Image) lv_image_set_rotation(obj, r);
                else lv_obj_set_style_transform_rotation(obj, r, LV_PART_MAIN);
            }
            else {
                const int32_t p = static_cast<int32_t>(std::lround(std::clamp(n, -100000.0, 100000.0)));
                if(kind == BindKind::X) lv_obj_set_x(obj, p); else lv_obj_set_y(obj, p);
            }
            break;
        }
        case BindKind::Options:
            // new options reset the selection: keep the selected index (the value binding only
            // speaks up when its own tag changes)
            if(wk == Widget::Dropdown) {
                uint32_t sel = lv_dropdown_get_selected(obj);
                lv_dropdown_set_options(obj, v.str.c_str());
                lv_dropdown_set_selected(obj, sel < lv_dropdown_get_option_count(obj) ? sel : 0);
            }
            else if(wk == Widget::Roller) {
                uint32_t sel = lv_roller_get_selected(obj);
                lv_roller_set_options(obj, v.str.c_str(), LV_ROLLER_MODE_NORMAL);
                lv_roller_set_selected(obj, sel < lv_roller_get_option_count(obj) ? sel : 0, LV_ANIM_OFF);
            }
            else break;
            // the widget's value binding looks again: with the new options its tag's value may be one of them now, or
            // not any more (and the "? (..)" entry of a roller went with the old options)
            if(screen)
                for(Binding* other : screen->bindings)
                    if(other->obj == obj && other->kind == BindKind::Value && other->tag) { other->unknown = false; other->apply_value(other->tag->get_number()); }
            break;
    }
}

void Binding::keep_own(lv_style_prop_t color, lv_style_prop_t opa)
{
    own_color.local = lv_obj_get_local_style_prop(obj, color, &own_color.value, part) == LV_STYLE_RES_FOUND;
    if(opa != LV_STYLE_PROP_INV) own_opa.local = lv_obj_get_local_style_prop(obj, opa, &own_opa.value, part) == LV_STYLE_RES_FOUND;
}

void Binding::put_color(lv_style_prop_t color, lv_style_prop_t opa, const std::optional<lv_color_t>& c)
{
    if(color_map.empty()) return;                        // (no map: the binding never set anything)
    auto put = [&](lv_style_prop_t prop, const OwnProp& own, lv_style_value_t mapped) {
        if(c) lv_obj_set_local_style_prop(obj, prop, mapped, part);
        else if(own.local) lv_obj_set_local_style_prop(obj, prop, own.value, part);
        else lv_obj_remove_local_style_prop(obj, prop, part);
    };
    lv_style_value_t cv{}, ov{};
    if(c) cv.color = *c;
    ov.num = LV_OPA_COVER;
    put(color, own_color, cv);
    if(opa != LV_STYLE_PROP_INV) put(opa, own_opa, ov);
}

// widget -> tag (two-way bindings)
void Binding::on_widget_changed(lv_obj_t* target)
{
    // OK on a field nobody typed into: nothing is written. The field holds the tag as it is SHOWN - with "decimals": 1
    // a tag of 0.15 is "0.1" - and a tap and OK wrote that text to the PLC (review 5, FR1). Nothing in the operation log.
    if(commit_on_ready && wk == Widget::Textarea && !has_mark(target, MARK_TYPED)) {
        end_edit_session(target);
        on_tag_changed(tag->get(), nullptr);
        return;
    }
    write_from_widget(target);
}

// The widget's value to the tag: write_tag (write_tag.hpp) - the operation log, the "Not sent" sign for a tag that is
// not written now (no connection, a read only row ...). Refused: the widget shows the tag again - a field that writes
// at every key keeps what is being typed when the value is what is wrong ("-" is on its way to "-5") - and a red note
// says what is wrong with the value.
bool Binding::write(lv_obj_t* target, const WriteInput& in, Value* written)
{
    WriteOrigin o;
    o.from = WriteFrom::Widget;
    o.source = this;
    o.secret = wk == Widget::Textarea && lv_textarea_get_password_mode(target);      // (never what was typed into a password field)
    o.field_note = true;
    const WriteResult r = write_tag(*tag, in, o);
    if(r.ok()) { if(written) *written = r.value; return true; }
    // (refused at the OK of the screen keyboard: the band says it, the keyboard stays open with what was typed - note_refusal)
    bool kept = false;
    if(r.step == WriteStep::Value)
        kept = note_refusal(target, r.fit == ValueFit::NotWhole ? sys_text("Not written: whole numbers only")
                                  : r.fit == ValueFit::OutOfRange ? sys_text("Not written: out of range") + "  " + range_text()
                                  : sys_text("Not written: not a number"));
    if(!kept && (r.step != WriteStep::Value || commit_on_ready || wk != Widget::Textarea)) on_tag_changed(tag->get(), nullptr);
    return false;
}

bool Binding::range(double& lo, double& hi, bool& has_lo, bool& has_hi) const
{
    has_lo = has_hi = false;
    double tmin = 0, tmax = 0;
    if(tag && tag->limits(tmin, tmax)) { lo = tmin; hi = tmax; has_lo = has_hi = true; }
    if(vmin && (!has_lo || *vmin > lo)) { lo = *vmin; has_lo = true; }
    if(vmax && (!has_hi || *vmax < hi)) { hi = *vmax; has_hi = true; }
    return has_lo || has_hi;
}

std::string Binding::range_text() const
{
    double lo = 0, hi = 0;
    bool has_lo = false, has_hi = false;
    if(!range(lo, hi, has_lo, has_hi)) return "";
    // in the units of the field (widget = tag * scale + offset)
    double wlo = lo * scale + offset, whi = hi * scale + offset;
    bool wl = has_lo, wh = has_hi;
    if(scale < 0) { std::swap(wlo, whi); std::swap(wl, wh); }
    auto num = [](double v) { return local_number_text(number_text(shown_number(v))); };
    if(wl && wh) return num(wlo) + " - " + num(whi);
    return wl ? ">= " + num(wlo) : "<= " + num(whi);
}

// The number typed into a field: the whole text, or nothing. "-" or "." and OK wrote 0, "1.2.3" wrote 1.2 (atof took
// what it understood - review 4 SAF9): now nothing is written, a red note says so, and a field that is confirmed
// (commit_on_ready) shows the tag again. A field that writes at every key keeps what is typed ("-" is on its way to
// "-5"); an empty one says nothing.
std::optional<double> Binding::typed_number(lv_obj_t* target)
{
    const std::string text = lv_textarea_get_text(target);
    const auto n = parse_number(plain_number_text(text));
    if(n) { if(s_note && s_note_is_error()) hide_note(); return n; }
    // (never what was typed into a password field)
    const bool secret = wk == Widget::Textarea && lv_textarea_get_password_mode(target);
    bool kept = false;
    if(text.find_first_not_of(" \t") != std::string::npos)
        kept = note_refusal(target, sys_text("Not written: not a number") + (secret ? std::string() : "  (" + text + ")"));
    if(commit_on_ready && !kept) on_tag_changed(tag->get(), nullptr);
    return std::nullopt;
}

// A number typed for an int tag, in the units of the tag: a field with "scale": 0.1 on an int tag takes 12.7 - it is
// 127; what the division leaves of it, 127.00000000000001, is 127. (A fraction is refused by write_tag: 12.7 was written
// as 13, without a word - review 4.)
static double typed_for_tag(const Tag& tag, double v)
{
    if(tag.type() == TagType::Int && std::isfinite(v) && std::fabs(v - std::round(v)) <= 1e-9 * std::max(1.0, std::fabs(v))) return std::round(v);
    return v;
}

void Binding::write_from_widget(lv_obj_t* target)
{
    if(commit_on_ready) end_edit_session(target);   // edit session over
    if(commit_on_ready && wk == Widget::Textarea && lv_textarea_get_text(target)[0] == '\0') {
        // Emptied (Clear, backspace) and confirmed. A number field at the OK of the screen keyboard: refused, the
        // keyboard stays and the band says to type a value (issue #651: nothing that could be seen happened).
        // Else (Enter, a text tag) nothing is written and the field shows the tag again.
        const bool number = tag->type() == TagType::Float || tag->type() == TagType::Int;
        if(!number || !ok_in_progress(target) || !note_refusal(target, sys_text("Not written: no value"))) on_tag_changed(tag->get(), nullptr);
        return;
    }
    if(kind == BindKind::Checked) {
        bool on = lv_obj_has_state(target, LV_STATE_CHECKED);
        if(invert) on = !on;
        if(cmp == Cmp::Eq && cmp_tag) { if(on) write(target, WriteInput::exact(cmp_tag->get())); }          // radio button: copy the compared tag
        else if(cmp == Cmp::Eq && !cmp_is_str) { if(on) write(target, WriteInput::exact(Value::number(cmp_num))); }
        else write(target, WriteInput::exact(Value::number(on ? 1 : 0)));
        return;
    }
    if(kind == BindKind::Text) {
        if(wk == Widget::Textarea) {
            // (a number is typed with the decimal sign of the locale, and read with a point)
            const bool number = tag->type() == TagType::Float || tag->type() == TagType::Int;
            Value written;
            if(number) {
                const auto n = typed_number(target);
                if(!n) return;                                   // (not a number: nothing is written, said)
                // (out of the tag's limits: it was written as the nearest limit, without a word - as the number
                // fields below were; review 4, SAF17)
                double lo = 0, hi = 0;
                bool has_lo = false, has_hi = false;
                if(range(lo, hi, has_lo, has_hi) && ((has_lo && *n < lo) || (has_hi && *n > hi))) {
                    if(!note_refusal(target, sys_text("Not written: out of range") + "  " + range_text()) && commit_on_ready)
                        on_tag_changed(tag->get(), nullptr);
                    return;
                }
                if(!write(target, WriteInput::exact(Value::number(typed_for_tag(*tag, *n))), &written)) return;
            }
            else if(!write(target, WriteInput::exact(Value::string(lv_textarea_get_text(target))), &written)) return;
            if(commit_on_ready) on_tag_changed(written, nullptr);      // normalised echo: what was written, as the field shows it
        }
        return;
    }
    if(kind == BindKind::Value) {
        double wv = 0;
        switch(wk) {
            case Widget::Slider:   wv = lv_slider_get_value(target); break;
            case Widget::Arc:      wv = lv_arc_get_value(target); break;
            case Widget::Dropdown: wv = lv_dropdown_get_selected(target); break;
            case Widget::Roller:
                wv = lv_roller_get_selected(target);
                if(unknown && wv + 1 >= lv_roller_get_option_count(target)) return;   // (the "? (..)" entry: not a choice)
                break;
            case Widget::Textarea: {
                const auto n = typed_number(target);
                if(!n) return;                                   // (not a number: nothing is written, said)
                wv = *n;
                break;
            }
            default: return;
        }
        double tv = scale != 0 ? (wv - offset) / scale : wv;
        if(wk == Widget::Textarea) {
            // A typed value out of the range was written as the nearest limit, without a word (review 3 U2): it is not
            // written, the field shows the tag again and a red note says what may be typed.
            double lo = 0, hi = 0;
            bool has_lo = false, has_hi = false;
            if(range(lo, hi, has_lo, has_hi) && ((has_lo && tv < lo) || (has_hi && tv > hi))) {
                if(!note_refusal(target, sys_text("Not written: out of range") + "  " + range_text()) && commit_on_ready)
                    apply_value(tag->get_number());
                return;
            }
        }
        // A slider or an arc stops at the ends of its range and the tag's limits (what it can be pulled to is wider than
        // what the tag takes); a typed number and the choice of a list are refused when the tag does not take them.
        const bool clamps = wk == Widget::Slider || wk == Widget::Arc;
        if(clamps) {
            if(vmin && tv < *vmin) tv = *vmin;
            if(vmax && tv > *vmax) tv = *vmax;
        }
        else tv = typed_for_tag(*tag, tv);
        Value written;
        if(!write(target, clamps ? WriteInput::clamped(tv) : WriteInput::exact(Value::number(tv)), &written)) return;
        // show what was actually written (clamped by min/max and the tag limits, formatted) - also a slider, an arc or a
        // list whose own range is wider than the tag's limits: it stayed on 80 while the tag held 50 (review 4, SAF17)
        // (and a list that showed "? (..)": it shows the choice now). Not the tag: a tag its device reads shows the value
        // after the next read (#483) - the widget shows the tag then (Tag::show_again)
        if(commit_on_ready || unknown || (wk != Widget::Textarea && written.as_number() != tv)) apply_value(written.as_number());
    }
}

void AnimSpec::update()
{
    const bool want = cond && (!screen || screen->shown);
    if(want) start();
    else stop();
}

// While no screen is shown at all (screens built for a test, or between unload and the first
// show) every widget is kept up to date.
bool s_some_screen_shown = false;

void Binding::tag_event(const Value& v, const void* source)
{
    if(screen && !screen->shown && s_some_screen_shown) { if(source != this) stale = true; return; }
    if(two_way && !commit_on_ready && source != this && lv_obj_has_state(obj, LV_STATE_PRESSED)) { held_back = true; return; }
    on_tag_changed(v, source);
}

void Binding::release()
{
    if(!held_back) return;
    held_back = false;
    // (a write while it was held: the read after it shows the tag - Tag::show_again; shown now it would jump back to the
    // value read before and then on)
    if(!tag->resync_pending()) on_tag_changed(tag->get(), nullptr);
}

} // namespace ui_detail

void Ui::Impl::on_widget_value_changed(lv_event_t* e)
{
    Binding* b = static_cast<Binding*>(lv_event_get_user_data(e));
    if(ta_showing()) return;                // (the tag is being shown in a text field: not an entry)
    if(b->write_on_release && lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
        // moved by a finger (a pointer): written when it is let go (Binding::pending_write)
        lv_indev_t* in = lv_indev_active();
        if(in && lv_indev_get_type(in) == LV_INDEV_TYPE_POINTER) { b->pending_write = true; return; }
    }
    b->pending_write = false;
    if(ui().impl_->denied(lv_event_get_target_obj(e))) { b->on_tag_changed(b->tag->get(), nullptr); return; }   // show the tag again
    // (a field of a system settings screen, typed there: what its guarded tags take - see touched_on_system_screen)
    Impl& m = *ui().impl_;
    const bool was = m.system_touch;
    m.system_touch = b->screen && b->screen->name.rfind("__system", 0) == 0;
    b->on_widget_changed(lv_event_get_target_obj(e));
    m.system_touch = was;
}

// ---------------------------------------------------------------- bindings

void Ui::Impl::parse_cmp(Binding& b, const json& spec)
{
    static const struct { const char* k; Cmp c; } tbl[] = {
        { "eq", Cmp::Eq }, { "ne", Cmp::Ne }, { "gt", Cmp::Gt }, { "lt", Cmp::Lt }, { "ge", Cmp::Ge }, { "le", Cmp::Le },
    };
    for(const auto& t : tbl) {
        const json* v = jget(spec, t.k);
        if(!v) continue;
        b.cmp = t.c;
        if(v->is_object()) {
            // { "gt": { "tag": "temp_hi" } } - compare with another tag, re-evaluated when either changes
            std::string other = jstr(*v, "tag", "");
            b.cmp_tag = tags().find(other);
            if(!b.cmp_tag) { HML_WARN("bind: unknown compare tag '%s'", other.c_str()); b.cmp = Cmp::None; }
            return;
        }
        if(v->is_string()) {
            b.cmp_is_str = true;
            b.cmp_str = v->get<std::string>();
            // allow "eq": "3" on numeric tags
            if(b.tag->type() != TagType::String) { b.cmp_is_str = false; b.cmp_num = std::atof(b.cmp_str.c_str()); }
        }
        else b.cmp_num = jscalar_to_number(*v);
        return;
    }
}

// "animate": one object or a list of them.
//   prop      opa (0-100) | x | y | w | h (px) | rotation (degrees) | zoom (1 = as it is) | bg_color | text_color
//             | frames ("files": pictures shown one after the other; image widgets)
//   from, to  the two ends ("from" default: what the widget has now)
//   time      ms for one way (default 1000);  delay ms;  playback: true = there and back
//   repeat    how many times (default: for ever)
//   path      linear (default) | ease_in | ease_out | ease_in_out | step (jumps at the end of "time")
//   when      a tag ("alarm") or a condition ({ "tag": "state", "eq": 2 }): it runs only while that holds
//   preset    "blink" | "pulse" | "spin": the keys above filled in (they can still be given)
// Something that flashes faster than 3 times a second can trigger seizures: opa and colour
// animations are slowed down to that.
void Ui::Impl::parse_animate(lv_obj_t* obj, Widget wk, const json& w)
{
    const json* list = jget(w, "animate");
    if(!list) return;
    for(json j : list->is_array() ? *list : json::array({ *list })) {
        if(j.is_string()) j = json{ { "preset", j } };
        if(!j.is_object()) { HML_WARN("animate: an animation is an object { \"prop\": ... }"); continue; }
        const std::string preset = jstr(j, "preset", "");
        auto dflt = [&](const char* k, const json& v) { if(!j.contains(k)) j[k] = v; };
        if(iequals(preset, "blink")) { dflt("prop", "opa"); dflt("to", 0); dflt("time", 500); dflt("playback", true); dflt("path", "step"); }
        else if(iequals(preset, "pulse")) { dflt("prop", "opa"); dflt("to", 35); dflt("time", 700); dflt("playback", true); dflt("path", "ease_in_out"); }
        else if(iequals(preset, "spin")) { dflt("prop", "rotation"); dflt("from", 0); dflt("to", 360); dflt("time", 2000); }
        else if(!preset.empty()) { HML_WARN("animate: unknown preset '%s' (blink, pulse, spin)", preset.c_str()); continue; }

        auto a = std::make_unique<AnimSpec>();
        a->obj = obj;
        a->screen = building;
        a->image = wk == Widget::Image;
        const std::string prop = jstr(j, "prop", "");
        using P = AnimSpec::Prop;
        static const std::pair<const char*, P> props[] = { { "opa", P::Opa }, { "x", P::X }, { "y", P::Y }, { "w", P::W }, { "h", P::H }, { "rotation", P::Rotation },
            { "zoom", P::Zoom }, { "bg_color", P::BgColor }, { "text_color", P::TextColor }, { "frames", P::Frames } };
        bool known = false;
        for(const auto& [n, p] : props) if(iequals(prop, n)) { a->prop = p; known = true; }
        if(!known) { HML_WARN("animate: unknown prop '%s' (opa, x, y, w, h, rotation, zoom, bg_color, text_color, frames)", prop.c_str()); continue; }

        a->time = static_cast<uint32_t>(std::clamp(jnum(j, "time", 1000), 20.0, 3600000.0));
        a->delay = static_cast<uint32_t>(std::clamp(jnum(j, "delay", 0), 0.0, 3600000.0));
        a->playback = jbool(j, "playback", false);
        a->repeat = static_cast<uint32_t>(std::clamp(jnum(j, "repeat", 0), 0.0, 65000.0));
        const std::string path = jstr(j, "path", "linear");
        a->path = iequals(path, "ease_in") ? lv_anim_path_ease_in : iequals(path, "ease_out") ? lv_anim_path_ease_out
                : iequals(path, "ease_in_out") ? lv_anim_path_ease_in_out : iequals(path, "step") ? lv_anim_path_step : lv_anim_path_linear;
        if(!iequals(path, "linear") && a->path == lv_anim_path_linear) HML_WARN("animate: unknown path '%s' (linear, ease_in, ease_out, ease_in_out, step)", path.c_str());

        const bool has_from = j.contains("from");
        // the point it turns and grows around: the widget's "pivot_x" / "pivot_y", else its centre (an image has its
        // own, set when it was built: lv_image_set_pivot)
        auto set_pivot = [&] {
            lv_obj_set_style_transform_pivot_x(obj, parse_pivot(jget(w, "pivot_x"), "pivot_x"), LV_PART_MAIN);
            lv_obj_set_style_transform_pivot_y(obj, parse_pivot(jget(w, "pivot_y"), "pivot_y"), LV_PART_MAIN);
        };
        if(!j.contains("to") && a->prop != P::Frames) { HML_WARN("animate: '%s' needs \"to\"", prop.c_str()); continue; }
        switch(a->prop) {
            case P::Opa:
                a->rest = lv_obj_get_style_opa(obj, LV_PART_MAIN);
                a->from = has_from ? pct_to_opa(static_cast<int32_t>(jnum(j, "from", 100))) : a->rest;
                a->to = pct_to_opa(static_cast<int32_t>(jnum(j, "to", 0)));
                break;
            case P::X: case P::Y: case P::W: case P::H:
                a->rest = a->prop == P::X ? lv_obj_get_style_x(obj, LV_PART_MAIN) : a->prop == P::Y ? lv_obj_get_style_y(obj, LV_PART_MAIN)
                        : a->prop == P::W ? lv_obj_get_style_width(obj, LV_PART_MAIN) : lv_obj_get_style_height(obj, LV_PART_MAIN);
                a->from = has_from ? static_cast<int32_t>(jnum(j, "from", 0)) : a->rest;
                a->to = static_cast<int32_t>(jnum(j, "to", 0));
                break;
            case P::Rotation:
                a->rest = a->image ? lv_image_get_rotation(obj) : 0;
                a->from = has_from ? static_cast<int32_t>(jnum(j, "from", 0) * 10) : a->rest;
                a->to = static_cast<int32_t>(jnum(j, "to", 0) * 10);
                if(!a->image) set_pivot();
                break;
            case P::Zoom:
                a->rest = a->image ? static_cast<int32_t>(lv_image_get_scale(obj)) : 256;
                a->from = has_from ? static_cast<int32_t>(jnum(j, "from", 1) * 256) : a->rest;
                a->to = static_cast<int32_t>(jnum(j, "to", 1) * 256);
                if(!a->image) set_pivot();
                break;
            case P::BgColor: case P::TextColor:
                a->c_rest = a->prop == P::BgColor ? lv_obj_get_style_bg_color(obj, LV_PART_MAIN) : lv_obj_get_style_text_color(obj, LV_PART_MAIN);
                a->c_from = has_from ? parse_color(jstr(j, "from", ""), a->c_rest) : a->c_rest;
                a->c_to = parse_color(jstr(j, "to", ""), a->c_rest);
                a->from = 0; a->to = 255;
                break;
            case P::Frames: {
                if(!a->image) { HML_WARN("animate: \"frames\" is for image widgets"); break; }
                if(const json* fl = jget(j, "files"); fl && fl->is_array())
                    for(const json& f : *fl) if(f.is_string()) { const std::string p = image_path(base_dir, f.get<std::string>()); if(!p.empty()) a->files.push_back(keep_path(p)); }
                if(const void* src = lv_image_get_src(obj)) a->rest_file = static_cast<const char*>(src);
                a->from = 0; a->to = static_cast<int32_t>(a->files.size());
                a->playback = false;
                a->path = lv_anim_path_linear;
                break;
            }
        }
        if(a->prop == P::Frames && a->files.size() < 2) { HML_WARN("animate: \"frames\" needs \"files\" with two pictures or more"); continue; }
        // at most three flashes a second
        if(a->prop == P::Opa || a->prop == P::BgColor || a->prop == P::TextColor) {
            const uint32_t min_time = a->playback ? 167 : 334;
            if(a->time < min_time) { HML_WARN("animate: %u ms flashes faster than 3 times a second; %u ms is used", static_cast<unsigned>(a->time), static_cast<unsigned>(min_time)); a->time = min_time; }
        }

        AnimSpec* raw = a.get();
        anims.push_back(std::move(a));
        if(const json* when = jget(j, "when")) {
            raw->cond = false;
            BindOpts saved = bind_opts;
            bind_opts = BindOpts{};
            bind_opts.anim = raw;
            if(!add_binding(obj, wk, BindKind::Anim, *when, false)) HML_WARN("animate: it never runs (its \"when\" names no tag)");
            bind_opts = saved;
        }
        raw->update();
    }
}

inline namespace ui_detail {
bool binding_shows_stale(const Binding& b)
{
    return (b.tag && b.tag->follows_device()) || (b.cmp_tag && b.cmp_tag->follows_device());
}
// ---- the stale look
// Greyed, not translucent: every colour of the widget and of what is in it goes some of the way to grey. With an
// opacity alone the widget below showed through - a stale "HIGH" lamp over the "NORMAL" one read as both (issue 423).
// How far: 30 %. It was 60 %, and a text alone at half strength on top of that - plainly stale, and hardly to be read:
// 3.0 : 1 for a white text on a dark panel, 1.5 : 1 for the chosen recipe, white on orange (review 5 U5). What is
// stale is the value a person may still have to read ("what was the last one?"), so the veil is thin and the text is
// looked after: stale_readable().
constexpr lv_opa_t kStaleVeil = LV_OPA_30;
constexpr lv_opa_t kStaleFaint = LV_OPA_80;                    // a text alone, on top of the veil
constexpr double   kStaleContrast = 4.5;                        // WCAG AA for a text
static const lv_color_t kStaleGrey = lv_color_hex(0x808080);

lv_style_t* stale_style()
{
    static lv_style_t st;
    static bool made = false;
    // (as solid as it is when it can be pressed: a widget that is disabled is drawn at 40 % - "-10" while the mode is
    // Auto - and under the veil nothing of it could be read. Whether it can be pressed is itself an old value now.)
    if(!made) { lv_style_init(&st); lv_style_set_recolor(&st, kStaleGrey); lv_style_set_recolor_opa(&st, kStaleVeil); lv_style_set_opa(&st, LV_OPA_COVER); made = true; }
    return &st;
}
lv_style_t* stale_faint_style()
{
    static lv_style_t st;
    static bool made = false;
    if(!made) { lv_style_init(&st); lv_style_set_opa(&st, kStaleFaint); made = true; }
    return &st;
}
// A stale BUTTON is drawn in one fixed way: a dark grey fill with a lighter edge, its texts white - 8.4 : 1, and the
// same on the dark and the light theme. The veil never reached a button's fill (its text was the stale widget - the
// label in it - and the fill stayed as live, also in 0.9.1), and a veiled red, blue or theme-blue fill gave its text
// 2.9 .. 3.6 : 1, or left dark text on a bright fill that looked live (review 5, Z3). A fill of the button's own (a
// bound bg_color, a pressed or checked colour) does not come through: what it says is an old value too (Z4).
static const lv_color_t kStaleButtonFill = lv_color_hex(0x4d4d4d), kStaleButtonEdge = lv_color_hex(0x9e9e9e), kStaleButtonText = lv_color_hex(0xffffff);
lv_style_t* stale_button_style()
{
    static lv_style_t st;
    static bool made = false;
    if(!made) {
        lv_style_init(&st);
        lv_style_set_bg_color(&st, kStaleButtonFill);
        lv_style_set_bg_opa(&st, LV_OPA_COVER);
        lv_style_set_bg_grad_dir(&st, LV_GRAD_DIR_NONE);
        lv_style_set_bg_image_opa(&st, LV_OPA_TRANSP);
        lv_style_set_border_color(&st, kStaleButtonEdge);
        lv_style_set_border_width(&st, 2);
        lv_style_set_border_opa(&st, LV_OPA_COVER);
        lv_style_set_text_color(&st, kStaleButtonText);
        lv_style_set_recolor_opa(&st, LV_OPA_TRANSP);                 // (the theme veils a disabled button: whether it can be pressed is an old value too)
        lv_style_set_opa(&st, LV_OPA_COVER);
        made = true;
    }
    return &st;
}
bool is_button(lv_obj_t* obj) { return obj && lv_obj_check_type(obj, &lv_button_class); }
lv_obj_t* stale_widget(lv_obj_t* obj)
{
    // the text of a button is a label in it: the button is what is stale (its fill too)
    lv_obj_t* parent = obj ? lv_obj_get_parent(obj) : nullptr;
    return obj && lv_obj_check_type(obj, &lv_label_class) && is_button(parent) ? parent : obj;
}
// The mark of a stale widget, over it and what is in it: a dashed edge of a colour nothing else on a screen has (magenta)
// and a "?" in its top left corner. The grey alone was one more grey: on a grey screen (ISA-101) a stale button looked
// like a live button of a grey style (#735). A mark, not a colour of the widget, as other HMIs do (Ignition: a red edge
// and an icon; FactoryTalk Optix: a red edge; zenon: a red square) - a shape too, not only a colour. Inside the widget
// (nothing outside it is drawn over); a widget under 24 px gets the corner only, without the "?".
static const lv_color_t kStaleMark = lv_color_hex(0xd000d0);   // (white on it: 4.6 : 1)
static void stale_mark_draw(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_current_target_obj(e);
    if(!lv_obj_has_state(obj, LV_STATE_USER_4)) return;
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    const int32_t w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    if(w < 6 || h < 6) return;
    const bool small = w < 24 || h < 24;
    if(!small) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color = kStaleMark;
        d.width = 2;
        d.dash_width = 6;
        d.dash_gap = 4;
        d.opa = LV_OPA_COVER;
        const int32_t x1 = a.x1 + 1, y1 = a.y1 + 1, x2 = a.x2 - 1, y2 = a.y2 - 1;
        const int32_t pts[4][4] = { { x1, y1, x2, y1 }, { x2, y1, x2, y2 }, { x2, y2, x1, y2 }, { x1, y2, x1, y1 } };
        for(const auto& p : pts) {
            d.p1.x = static_cast<lv_value_precise_t>(p[0]); d.p1.y = static_cast<lv_value_precise_t>(p[1]);
            d.p2.x = static_cast<lv_value_precise_t>(p[2]); d.p2.y = static_cast<lv_value_precise_t>(p[3]);
            lv_draw_line(layer, &d);
        }
    }
    const int32_t side = small ? std::min<int32_t>(8, std::min(w, h)) : 14;
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = kStaleMark;
    r.bg_opa = LV_OPA_COVER;
    lv_area_t c{ a.x1, a.y1, a.x1 + side - 1, a.y1 + side - 1 };
    lv_draw_rect(layer, &r, &c);
    if(small) return;
    lv_draw_label_dsc_t t;
    lv_draw_label_dsc_init(&t);
    t.color = lv_color_white();
    t.font = &lv_font_montserrat_12;
    t.align = LV_TEXT_ALIGN_CENTER;
    t.text = "?";
    lv_area_t tc{ c.x1, c.y1 + 1, c.x2, c.y2 };
    lv_draw_label(layer, &t, &tc);
}

void add_stale_styles(lv_obj_t* obj)
{
    lv_obj_add_event_cb(obj, stale_mark_draw, LV_EVENT_DRAW_POST, nullptr);
    if(is_button(obj)) { lv_obj_add_style(obj, stale_button_style(), LV_STATE_USER_4); return; }
    lv_obj_add_style(obj, stale_style(), LV_STATE_USER_4);
    lv_obj_add_style(obj, stale_faint_style(), static_cast<lv_state_t>(LV_STATE_USER_3 | LV_STATE_USER_4));   // (both: then it is the one that counts)
}
// The widget, or something in it, fills a place: a background, a picture. (The parts of a bar, an arc or a meter are
// lines over their own widget: they hide nothing that is to be read.)
static bool covers(lv_obj_t* obj)
{
    if(lv_obj_get_style_bg_opa(obj, LV_PART_MAIN) > LV_OPA_TRANSP || lv_obj_get_style_bg_image_src(obj, LV_PART_MAIN)) return true;
    if(lv_obj_check_type(obj, &lv_image_class)) return true;
    if(is_vector_shape(obj) && shape_fills(obj)) return true;      // (a filled shape hides what is behind it; a bare outline does not)
    const uint32_t n = lv_obj_get_child_count(obj);
    for(uint32_t i = 0; i < n; i++) if(covers(lv_obj_get_child(obj, static_cast<int32_t>(i)))) return true;
    return false;
}

// ---- a stale text can be read: 4.5 : 1 against what is behind it
// The veil takes contrast away (text and background go towards the same grey), and some texts have little to give:
// white on the orange of a chosen row, on the blue or red of a button. So after the veil is on, every text of the
// widget is looked at as it will be drawn - its colour and the colour of the fill behind it, both through the veil -
// and where it would read worse than 4.5 : 1 it is put right, for the time the widget is stale (state LV_STATE_USER_2,
// with colours of its own): first the text goes towards white or black, whichever reads better there; if that is not
// enough the fill behind it goes the other way (only a fill of the stale widget itself: what lies behind a stale
// text alone is not ours to change). A lamp without a text keeps its colour under the veil.
namespace {

double channel(uint8_t v)
{
    const double c = v / 255.0;
    return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}
double luminance(lv_color_t c) { return 0.2126 * channel(c.red) + 0.7152 * channel(c.green) + 0.0722 * channel(c.blue); }

// The parts of a widget that are a text (with the colour "text_color" of that part).
std::vector<lv_part_t> text_parts(lv_obj_t* o)
{
    if(lv_obj_has_class(o, &lv_label_class) || lv_obj_has_class(o, &lv_checkbox_class) || lv_obj_has_class(o, &lv_dropdown_class)) return { LV_PART_MAIN };
    if(lv_obj_has_class(o, &lv_roller_class)) return { LV_PART_MAIN, LV_PART_SELECTED };
    if(lv_obj_has_class(o, &lv_table_class) || lv_obj_has_class(o, &lv_buttonmatrix_class)) return { LV_PART_ITEMS };
    return {};
}

// How many veils lie on what this widget draws (its own and those of the widgets it is in), and how faint it is drawn.
int veils(lv_obj_t* o)
{
    int n = 0;
    for(; o; o = lv_obj_get_parent(o)) if(lv_obj_has_state(o, LV_STATE_USER_4)) n++;
    return n;
}
lv_color_t veiled(lv_color_t c, int n)
{
    for(int i = 0; i < n; i++) c = lv_color_mix(kStaleGrey, c, kStaleVeil);
    return c;
}
int strength(lv_obj_t* o)
{
    int opa = 255;
    for(; o; o = lv_obj_get_parent(o)) opa = opa * lv_obj_get_style_opa(o, LV_PART_MAIN) / 255;
    return opa;
}

struct Fill { lv_obj_t* obj = nullptr; lv_part_t part = LV_PART_MAIN; };
// What a text of this part is drawn on: the part's own background, the widget's, or that of the nearest widget it is in.
Fill fill_behind(lv_obj_t* o, lv_part_t part)
{
    if(part != LV_PART_MAIN && lv_obj_get_style_bg_opa(o, part) >= LV_OPA_50) return { o, part };
    for(; o; o = lv_obj_get_parent(o)) if(lv_obj_get_style_bg_opa(o, LV_PART_MAIN) >= LV_OPA_50) return { o, LV_PART_MAIN };
    return {};
}

// A colour of its own for the time the widget is stale: a local style for LV_STATE_USER_2, and that state.
// The state first, the colour after: a state that changes a colour starts the transition of the widget's theme (a
// button's), and the colour would come over 80 ms, from a start LVGL works out at that moment - on one machine the
// fill of a button never arrived (the CI on Windows: the text had turned dark, the fill had stayed). A colour that is
// set while the state is on is there at once. For the same reason it is taken away before the state is (forget_readable).
const lv_part_t kReadableParts[] = { LV_PART_MAIN, LV_PART_ITEMS, LV_PART_SELECTED };

void put_right(lv_obj_t* o, lv_part_t part, lv_style_prop_t prop, lv_color_t color)
{
    if(!lv_obj_has_state(o, LV_STATE_USER_2)) {
        for(lv_part_t p : kReadableParts)                        // (nothing of an earlier time is left to come back with the state)
            for(lv_style_prop_t old : { LV_STYLE_TEXT_COLOR, LV_STYLE_BG_COLOR })
                lv_obj_remove_local_style_prop(o, old, static_cast<lv_style_selector_t>(p) | static_cast<lv_style_selector_t>(LV_STATE_USER_2));
        lv_obj_add_state(o, LV_STATE_USER_2);
    }
    lv_style_value_t v;
    v.num = 0;
    v.color = color;
    lv_obj_set_local_style_prop(o, prop, v, static_cast<lv_style_selector_t>(part) | static_cast<lv_style_selector_t>(LV_STATE_USER_2));
}

// How a text and the fill behind it are drawn: through so many veils, the text so strong (of 255).
struct Drawn { int text_veils = 0, fill_veils = 0, opa = 255; };
double drawn_ratio(const Drawn& d, lv_color_t text, lv_color_t fill)
{
    const lv_color_t b = veiled(fill, d.fill_veils);
    lv_color_t t = veiled(text, d.text_veils);
    if(d.opa < 255) t = lv_color_mix(t, b, static_cast<lv_opa_t>(d.opa));
    const double lt = luminance(t), lb = luminance(b);
    return (std::max(lt, lb) + 0.05) / (std::min(lt, lb) + 0.05);
}
lv_color_t towards(lv_color_t from, lv_color_t to, int step) { return lv_color_mix(to, from, static_cast<lv_opa_t>(step * 255 / 16)); }
// The least step (of 16) of the text towards `to` that reads well enough against the fill - or of the fill towards
// `to` against the text; 17: none does.
int least_text(const Drawn& d, lv_color_t text, lv_color_t to, lv_color_t fill, double want)
{
    for(int k = 0; k <= 16; k++) if(drawn_ratio(d, towards(text, to, k), fill) >= want) return k;
    return 17;
}
int least_fill(const Drawn& d, lv_color_t text, lv_color_t fill, lv_color_t to, double want)
{
    for(int k = 0; k <= 16; k++) if(drawn_ratio(d, text, towards(fill, to, k)) >= want) return k;
    return 17;
}

void readable(lv_obj_t* root, lv_obj_t* o, lv_part_t part)
{
    // (put right already: a look at what came since. A fill that was changed for another text has the state too -
    // then this text is looked at against the fill as it is now.)
    if(lv_obj_has_state(o, LV_STATE_USER_2)) {
        lv_style_value_t had;
        had.num = 0;
        if(lv_obj_get_local_style_prop(o, LV_STYLE_TEXT_COLOR, &had, static_cast<lv_style_selector_t>(part) | static_cast<lv_style_selector_t>(LV_STATE_USER_2)) == LV_STYLE_RES_FOUND) return;
    }
    const Fill f = fill_behind(o, part);
    if(!f.obj) return;
    // a text on a stale button: the one fixed colour of that look (stale_button_style), whatever colour it had
    if(f.part == LV_PART_MAIN && is_button(f.obj) && lv_obj_has_state(f.obj, LV_STATE_USER_4)) {
        if(f.obj != o) put_right(o, part, LV_STYLE_TEXT_COLOR, kStaleButtonText);
        return;
    }
    bool ours = false;                                           // the fill is the stale widget's
    for(lv_obj_t* p = f.obj; p && !ours; p = lv_obj_get_parent(p)) ours = p == root;
    Drawn d;
    d.text_veils = veils(o);
    d.fill_veils = veils(f.obj);
    d.opa = strength(o);
    const double want = kStaleContrast + 0.1;                    // (a little over: the colours are rounded on their way)
    const lv_color_t text = lv_obj_get_style_text_color(o, part), fill = lv_obj_get_style_bg_color(f.obj, f.part);
    if(drawn_ratio(d, text, fill) >= want) return;
    const lv_color_t white = lv_color_white(), black = lv_color_black();
    const bool light = drawn_ratio(d, white, fill) >= drawn_ratio(d, black, fill);      // the text reads better towards white
    const lv_color_t end = light ? white : black;
    const int k = least_text(d, text, end, fill, want);
    if(k <= 16 || !ours) {
        put_right(o, part, LV_STYLE_TEXT_COLOR, towards(text, end, k > 16 ? 16 : k));
        return;
    }
    // the fill as well: the text white and the fill darker, or the text black and the fill lighter - the smaller change
    const int darker = least_fill(d, white, fill, black, want);
    const int lighter = least_fill(d, black, fill, white, want);
    const bool to_dark = darker < lighter || (darker == lighter && light);
    put_right(o, part, LV_STYLE_TEXT_COLOR, to_dark ? white : black);
    // (the steps as a value of their own, not `std::min(to_dark ? darker : lighter, 16)`: MSVC 19.52 - the compiler of the
    // CI's Windows machines - made of that a read through the bytes of `fill` as if they were the address of the
    // chosen variable, and the runtime ended with an access violation at the moment a button became stale. Found in
    // the machine code; 19.51 and gcc compile the same line correctly.)
    int steps = to_dark ? darker : lighter;
    if(steps > 16) steps = 16;
    put_right(f.obj, f.part, LV_STYLE_BG_COLOR, towards(fill, to_dark ? black : white, steps));
}

void walk_readable(lv_obj_t* root, lv_obj_t* o)
{
    for(lv_part_t part : text_parts(o)) readable(root, o, part);
    const uint32_t n = lv_obj_get_child_count(o);
    for(uint32_t i = 0; i < n; i++) walk_readable(root, lv_obj_get_child(o, static_cast<int32_t>(i)));
}

void forget_readable(lv_obj_t* o)
{
    if(lv_obj_has_state(o, LV_STATE_USER_2)) {
        for(lv_part_t p : kReadableParts)                        // (the colours first, the state after: put_right)
            for(lv_style_prop_t prop : { LV_STYLE_TEXT_COLOR, LV_STYLE_BG_COLOR })
                lv_obj_remove_local_style_prop(o, prop, static_cast<lv_style_selector_t>(p) | static_cast<lv_style_selector_t>(LV_STATE_USER_2));
        lv_obj_remove_state(o, LV_STATE_USER_2);
    }
    const uint32_t n = lv_obj_get_child_count(o);
    for(uint32_t i = 0; i < n; i++) forget_readable(lv_obj_get_child(o, static_cast<int32_t>(i)));
}

} // namespace

void stale_readable(lv_obj_t* obj, bool afresh)
{
    if(!lv_obj_has_state(obj, LV_STATE_USER_4)) return;
    if(afresh) forget_readable(obj);
    walk_readable(obj, obj);
}

// A colour of a widget changed (a colour binding): a text of a stale widget that was put right for the colour before is
// looked at again now - a stale text kept the colour made for the old fill, 1.27 : 1 on the new one (review 5, Z4). The
// stale widget the widget is in (or is), and the stale ones in it: what lies behind them may be this colour.
void stale_colours_changed(lv_obj_t* obj)
{
    lv_obj_t* top = nullptr;
    for(lv_obj_t* o = obj; o; o = lv_obj_get_parent(o)) if(lv_obj_has_state(o, LV_STATE_USER_4)) top = o;
    if(top) { stale_readable(top, true); return; }
    const uint32_t n = lv_obj_get_child_count(obj);
    for(uint32_t i = 0; i < n; i++) stale_colours_changed(lv_obj_get_child(obj, static_cast<int32_t>(i)));
}

bool set_stale(lv_obj_t* obj, bool stale)
{
    if(stale == lv_obj_has_state(obj, LV_STATE_USER_4)) return false;
    if(!stale) {
        lv_obj_remove_state(obj, static_cast<lv_state_t>(LV_STATE_USER_4 | LV_STATE_USER_3));
        forget_readable(obj);
        return true;
    }
    // looked at now, not when the widget was made: its children and its colours are there
    const bool fills = covers(obj);
    lv_obj_add_state(obj, fills ? LV_STATE_USER_4 : static_cast<lv_state_t>(LV_STATE_USER_4 | LV_STATE_USER_3));
    return true;
}
} // namespace ui_detail

Binding* Ui::Impl::add_binding(lv_obj_t* obj, Widget wk, BindKind kind, const json& spec, bool two_way)
{
    std::string tagname = spec.is_string() ? spec.get<std::string>() : jstr(spec, "tag", "");
    Tag* tag = tags().find(tagname);
    if(!tag) { HML_WARN("bind: unknown tag '%s'", tagname.c_str()); return nullptr; }

    auto b = std::make_unique<Binding>();
    b->obj = obj; b->wk = wk; b->kind = kind; b->tag = tag;
    b->format = bind_opts.format;
    b->vmin = bind_opts.vmin;
    b->vmax = bind_opts.vmax;
    b->commit_on_ready = bind_opts.commit_on_ready;
    b->write_on_release = bind_opts.write_on_release;
    b->anim = bind_opts.anim;
    if(spec.is_object()) {
        b->format = jstr(spec, "format", bind_opts.format);
        b->invert = jbool(spec, "invert", false);
        b->scale = jnum(spec, "scale", 1);
        b->offset = jnum(spec, "offset", 0);
        std::string part = jstr(spec, "part", "main");
        if(iequals(part, "indicator")) b->part = LV_PART_INDICATOR;
        else if(iequals(part, "knob")) b->part = LV_PART_KNOB;
        parse_cmp(*b, spec);
        const json* map = jget(spec, "map");
        if(map && !map->is_object()) map = nullptr;
        if(map && wk == Widget::Image && kind == BindKind::Text) {          // (bind.src: value -> file)
            b->has_src_map = true;
            for(auto it = map->begin(); it != map->end(); ++it) {
                if(!it.value().is_string()) continue;
                if(iequals(it.key(), "default")) b->default_src = it.value().get<std::string>();
                else b->src_map.emplace_back(iequals(it.key(), "true") ? 1 : iequals(it.key(), "false") ? 0 : std::atof(it.key().c_str()), it.value().get<std::string>());
            }
        }
        else if(map && kind == BindKind::Text) {
            // value -> text ("@ID" in the language of the screens: they are rebuilt on a switch)
            for(auto it = map->begin(); it != map->end(); ++it) {
                std::string t;
                if(it.value().is_string()) t = texts().resolve(it.value().get<std::string>());
                else if(it.value().is_number() || it.value().is_boolean()) t = it.value().dump();
                else continue;
                b->text_map.add(iequals(it.key(), "default") ? "default" : it.key(), std::move(t));
            }
        }
        else if(map) {
            for(auto it = map->begin(); it != map->end(); ++it) {
                if(!it.value().is_string()) continue;
                const std::string t = it.value().get<std::string>();
                std::optional<lv_color_t> c;
                if(!((kind == BindKind::Fill || kind == BindKind::Stroke) && t == "none")) c = parse_color(t, lv_color_black());
                b->color_map.add(iequals(it.key(), "default") ? "default" : it.key(), c);
            }
        }
        two_way = jbool(spec, "two_way", two_way);
    }
    b->two_way = two_way;
    b->base_dir = base_dir;

    Binding* raw = b.get();
    raw->screen = building;
    if(building) building->bindings.push_back(raw);
    // what a PLC / device says: greyed while its driver is not connected or gives no value (show_stale) - an old value
    // is not shown as now. Every kind of binding: a lamp is a colour, a "visible", an animation as often as a text.
    // (the text of a button: the button is what is greyed - stale_widget)
    if(lv_obj_t* sw = stale_widget(obj); binding_shows_stale(*raw) && (!building || building->stale_objs.insert(sw).second)) add_stale_styles(sw);   // (once per widget)
    bindings.push_back(std::move(b));
    tag->subscribe(SubGroup::UI, [raw](Tag&, const Value& v, const void* src) { raw->tag_event(v, src); });
    if(raw->cmp_tag) {
        // the condition depends on a second tag: re-evaluate with the bound tag's current value
        raw->cmp_tag->subscribe(SubGroup::UI, [raw](Tag&, const Value&, const void*) { raw->tag_event(raw->tag->get(), nullptr); });
    }
    if(two_way && raw->commit_on_ready) {
        lv_obj_add_event_cb(obj, &Impl::on_widget_focus, LV_EVENT_FOCUSED, raw);
        lv_obj_add_event_cb(obj, &Impl::on_widget_press, LV_EVENT_PRESSED, raw);
        lv_obj_add_event_cb(obj, &Impl::on_widget_click, LV_EVENT_CLICKED, raw);
        lv_obj_add_event_cb(obj, &Impl::on_widget_insert, LV_EVENT_INSERT, raw);
        lv_obj_add_event_cb(obj, &Impl::on_widget_edited, LV_EVENT_VALUE_CHANGED, raw);
        // Only OK / Enter writes. The focus leaving the field did too (review 4 SAF8): a half-typed number - "9" on
        // the way to "950" - went to the PLC when the operator touched anything else, and that touch acted as well.
        // Leaving is cancelling: the tag is shown again, and a note says that what was typed was not written.
        lv_obj_add_event_cb(obj, &Impl::on_widget_blur, LV_EVENT_DEFOCUSED, raw);
        lv_obj_add_event_cb(obj, &Impl::on_widget_value_changed, LV_EVENT_READY, raw);      // keyboard OK / Enter
        lv_obj_add_event_cb(obj, &Impl::on_widget_cancel, LV_EVENT_CANCEL, raw);
    }
    else if(two_way) lv_obj_add_event_cb(obj, &Impl::on_widget_value_changed, LV_EVENT_VALUE_CHANGED, raw);
    if(two_way && !raw->commit_on_ready) {
        auto let_go = [](lv_event_t* e) {
            Binding* b = static_cast<Binding*>(lv_event_get_user_data(e));
            if(b->pending_write) Impl::on_widget_value_changed(e);   // (the value let go at; clears pending_write)
            b->release();
        };
        lv_obj_add_event_cb(obj, let_go, LV_EVENT_RELEASED, raw);
        lv_obj_add_event_cb(obj, let_go, LV_EVENT_PRESS_LOST, raw);
    }
    if(two_way && wk == Widget::Textarea && kind == BindKind::Value && !raw->range_text().empty()) {
        s_number_fields[obj] = raw;
        lv_obj_add_event_cb(obj, [](lv_event_t* e) { s_number_fields.erase(lv_event_get_target_obj(e)); if(s_note) hide_note(); }, LV_EVENT_DELETE, nullptr);
    }

    switch(kind) {                               // (before the binding sets anything)
        case BindKind::BgColor:      raw->keep_own(LV_STYLE_BG_COLOR, LV_STYLE_BG_OPA); break;
        case BindKind::TextColor:    raw->keep_own(LV_STYLE_TEXT_COLOR, LV_STYLE_PROP_INV); break;
        case BindKind::BorderColor:  raw->keep_own(LV_STYLE_BORDER_COLOR, LV_STYLE_BORDER_OPA); break;
        case BindKind::ImageRecolor: raw->keep_own(LV_STYLE_IMAGE_RECOLOR, LV_STYLE_IMAGE_RECOLOR_OPA); break;
        default: break;
    }
    raw->on_tag_changed(tag->get(), nullptr);   // initial value
    return raw;
}

// bind property with inverted meaning ("hidden", "disabled")
void Ui::Impl::add_binding_inverted(lv_obj_t* obj, Widget wk, BindKind kind, const json& spec)
{
    Binding* b = add_binding(obj, wk, kind, spec, false);
    if(!b) return;
    b->invert = !b->invert;
    b->on_tag_changed(b->tag->get(), nullptr);
}

void Ui::Impl::parse_bindings(lv_obj_t* obj, lv_obj_t* text_obj, Widget wk, const json& w)
{
    const json* bind = jget(w, "bind");
    if(!bind) return;
    lv_obj_t* tobj = text_obj ? text_obj : obj;
    const bool ta_two_way = bind_opts.has_natural ? bind_opts.natural_two_way : true;   // textarea-based widgets
    if(bind->is_string()) {
        // "bind": "tag" - pick the natural property of the widget
        if(bind_opts.has_natural) { add_binding(obj, wk, bind_opts.natural, *bind, bind_opts.natural_two_way); return; }
        switch(wk) {
            case Widget::Switch: case Widget::Checkbox: case Widget::Led: add_binding(obj, wk, BindKind::Checked, *bind, wk != Widget::Led); break;
            case Widget::Button: add_binding(obj, wk, BindKind::Checked, *bind, true); break;
            case Widget::Shape: add_binding(obj, wk, BindKind::Value, *bind, false); break;      // (the fill level)
            case Widget::Slider: case Widget::Bar: case Widget::Arc: case Widget::Dropdown: case Widget::Roller: case Widget::Meter:
                add_binding(obj, wk, BindKind::Value, *bind, wk != Widget::Bar && wk != Widget::Meter); break;
            case Widget::Textarea: add_binding(obj, wk, BindKind::Text, *bind, true); break;
            case Widget::DateTime: break;                    // (the widget reads and writes its tag itself)
            case Widget::Panel: case Widget::Spinner: add_binding(obj, wk, BindKind::Visible, *bind, false); break;
            default: add_binding(tobj, wk, BindKind::Text, *bind, false); break;
        }
        return;
    }
    if(!bind->is_object()) return;
    for(auto it = bind->begin(); it != bind->end(); ++it) {
        const std::string& k = it.key();
        const json& spec = it.value();
        if(iequals(k, "text")) add_binding(tobj, wk, BindKind::Text, spec, wk == Widget::Textarea && ta_two_way);
        else if(iequals(k, "value") && wk == Widget::DateTime) continue;
        else if(iequals(k, "value")) add_binding(obj, wk, BindKind::Value, spec, wk == Widget::Slider || wk == Widget::Arc || wk == Widget::Dropdown || wk == Widget::Roller || (wk == Widget::Textarea && ta_two_way));
        else if(iequals(k, "checked") || iequals(k, "on")) add_binding(obj, wk, BindKind::Checked, spec, wk == Widget::Switch || wk == Widget::Checkbox || wk == Widget::Button);
        else if(iequals(k, "visible")) add_binding(obj, wk, BindKind::Visible, spec, false);
        else if(iequals(k, "hidden")) add_binding_inverted(obj, wk, BindKind::Visible, spec);
        else if(iequals(k, "enabled")) add_binding(obj, wk, BindKind::Enabled, spec, false);
        else if(iequals(k, "disabled")) add_binding_inverted(obj, wk, BindKind::Enabled, spec);
        else if(iequals(k, "bg_color")) add_binding(obj, wk, BindKind::BgColor, spec, false);
        else if(iequals(k, "text_color")) add_binding(tobj, wk, BindKind::TextColor, spec, false);
        else if(iequals(k, "border_color")) add_binding(obj, wk, BindKind::BorderColor, spec, false);
        else if(iequals(k, "image_recolor")) {
            if(wk == Widget::Image) add_binding(obj, wk, BindKind::ImageRecolor, spec, false);
            else HML_WARN("bind: image_recolor is for image widgets");
        }
        else if(iequals(k, "fill") && (wk == Widget::Shape || wk == Widget::Line)) add_binding(obj, wk, BindKind::Fill, spec, false);
        else if(iequals(k, "stroke") && (wk == Widget::Shape || wk == Widget::Line)) add_binding(obj, wk, BindKind::Stroke, spec, false);
        else if(iequals(k, "options")) add_binding(obj, wk, BindKind::Options, spec, false);
        else if(iequals(k, "src")) add_binding(obj, wk, BindKind::Text, spec, false);
        else if(iequals(k, "x")) add_binding(obj, wk, BindKind::X, spec, false);
        else if(iequals(k, "y")) add_binding(obj, wk, BindKind::Y, spec, false);
        else if(iequals(k, "rotation")) {
            // (it turns round "pivot_x" / "pivot_y", else its centre; an image has its own pivot, set when it was built)
            if(wk != Widget::Image) {
                lv_obj_set_style_transform_pivot_x(obj, parse_pivot(jget(w, "pivot_x"), "pivot_x"), LV_PART_MAIN);
                lv_obj_set_style_transform_pivot_y(obj, parse_pivot(jget(w, "pivot_y"), "pivot_y"), LV_PART_MAIN);
            }
            add_binding(obj, wk, BindKind::Rotation, spec, false);
        }
        else HML_WARN("bind: unknown property '%s'", k.c_str());
    }
}

} // namespace hml
