// A vector shape drawn by ThorVG (shape_view.hpp, issue #542).
#include "shape_view.hpp"
#include "src/draw/lv_draw_private.h"
#include "src/misc/lv_area_private.h"
#include "ui.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace hml {
namespace {

struct ShapeView {
    enum class Kind { Rect, Ellipse, Polygon, Line, Pie } kind = Kind::Rect;
    float rx = 0, ry = 0;
    float start_angle = 270, sweep = 360;      // a pie (#688): degrees, 0 = right, clockwise (as LVGL's arc)
    std::vector<lv_fpoint_t> points;
    std::optional<lv_color_t> own_fill, own_empty_fill, own_stroke;      // as the JSON has them
    std::optional<lv_color_t> fill, empty_fill, stroke;                  // now
    float stroke_width = 1;
    std::vector<float> dash;                                             // as SVG: an odd count is already repeated; empty = solid
    lv_vector_stroke_join_t join = LV_VECTOR_STROKE_JOIN_MITER;
    lv_vector_stroke_cap_t cap = LV_VECTOR_STROKE_CAP_BUTT;      // (a line)
    bool arrow_start = false, arrow_end = false;                  // (a line)
    double min = 0, max = 100, value = 100;
    enum class From { Bottom, Top, Left, Right } from = From::Bottom;      // the side the level fills from (#687)

    bool has_stroke() const { return stroke.has_value() && stroke_width > 0; }

    // 0 .. 1; no number counts as 0
    float level() const
    {
        const double v = std::isnan(value) ? 0 : value;
        if(!(max > min)) return v >= max ? 1.f : 0.f;       // (a range of no width: above it is full, else empty)
        const double l = (v - min) / (max - min);
        return std::isnan(l) ? 0.f : static_cast<float>(std::clamp(l, 0.0, 1.0));
    }

    // the box of the points, from the widget's own corner
    void points_box(float& x1, float& y1, float& x2, float& y2) const
    {
        x1 = y1 = x2 = y2 = 0;
        if(points.empty()) return;
        x1 = x2 = points[0].x;
        y1 = y2 = points[0].y;
        for(const lv_fpoint_t& p : points) {
            x1 = std::min(x1, p.x); x2 = std::max(x2, p.x);
            y1 = std::min(y1, p.y); y2 = std::max(y2, p.y);
        }
    }
};

// A slice of the ellipse around c (radii rx, ry) from `start` degrees, `sweep` degrees on (0 = right, clockwise on the
// screen): the centre, the arc in cubic pieces of 90 degrees at most, back to the centre. 360 or more: the whole ellipse.
// (lv_vector_path_append_arc takes one radius: a box that is not square needs two)
void append_pie(lv_vector_path_t* path, lv_fpoint_t c, float rx, float ry, float start, float sweep)
{
    if(!(sweep > 0)) return;
    if(sweep >= 360) { lv_vector_path_append_circle(path, &c, rx, ry); return; }
    const float rad = 3.14159265358979f / 180;
    const auto at = [&](float ux, float uy) { return lv_fpoint_t{ c.x + rx * ux, c.y + ry * uy }; };
    lv_vector_path_move_to(path, &c);
    float t0 = start * rad;
    const lv_fpoint_t first = at(std::cos(t0), std::sin(t0));
    lv_vector_path_line_to(path, &first);
    const int n = static_cast<int>(std::ceil(sweep / 90));
    const float step = sweep * rad / static_cast<float>(n), k = 4.f / 3.f * std::tan(step / 4);
    for(int i = 0; i < n; i++) {
        const float t1 = t0 + step;
        const float c0 = std::cos(t0), s0 = std::sin(t0), c1 = std::cos(t1), s1 = std::sin(t1);
        const lv_fpoint_t p1 = at(c0 - k * s0, s0 + k * c0), p2 = at(c1 + k * s1, s1 - k * c1), p3 = at(c1, s1);
        lv_vector_path_cubic_to(path, &p1, &p2, &p3);
        t0 = t1;
    }
    lv_vector_path_close(path);
}

void add_outline(lv_vector_path_t* path, const ShapeView& s, const lv_area_t& a)
{
    const float x = static_cast<float>(a.x1), y = static_cast<float>(a.y1);
    const float w = static_cast<float>(lv_area_get_width(&a)), h = static_cast<float>(lv_area_get_height(&a));
    // (the stroke sits inside the box: its centre line is half a width in)
    const float inset = s.has_stroke() && s.kind != ShapeView::Kind::Polygon ? s.stroke_width / 2 : 0;
    switch(s.kind) {
    case ShapeView::Kind::Rect:
        if(w - 2 * inset > 0 && h - 2 * inset > 0)
            lv_vector_path_append_rectangle(path, x + inset, y + inset, w - 2 * inset, h - 2 * inset, s.rx, s.ry);
        break;
    case ShapeView::Kind::Ellipse:
        if(w - 2 * inset > 0 && h - 2 * inset > 0) {
            const lv_fpoint_t c{ x + w / 2, y + h / 2 };
            lv_vector_path_append_circle(path, &c, w / 2 - inset, h / 2 - inset);
        }
        break;
    case ShapeView::Kind::Pie:
        if(w - 2 * inset > 0 && h - 2 * inset > 0) append_pie(path, { x + w / 2, y + h / 2 }, w / 2 - inset, h / 2 - inset, s.start_angle, s.sweep);
        break;
    case ShapeView::Kind::Line:
        break;      // (drawn by draw_line)
    case ShapeView::Kind::Polygon:
        for(size_t i = 0; i < s.points.size(); i++) {
            const lv_fpoint_t p{ x + s.points[i].x, y + s.points[i].y };
            if(i == 0) lv_vector_path_move_to(path, &p);
            else lv_vector_path_line_to(path, &p);
        }
        if(s.points.size() >= 2) lv_vector_path_close(path);
        break;
    }
}

// The fill of the path in `color`, only inside `part` (and the layer's clip).
// lv_draw_vector_dsc_create takes the clip of the layer as its scissor: so the clip is narrowed first, and put back after.
void fill_part(lv_layer_t* layer, lv_vector_path_t* path, lv_color_t color, const lv_area_t& part)
{
    const lv_area_t saved = layer->_clip_area;
    lv_area_t clip;
    if(lv_area_intersect(&clip, &saved, &part)) {
        layer->_clip_area = clip;
        lv_draw_vector_dsc_t* dsc = lv_draw_vector_dsc_create(layer);
        lv_draw_vector_dsc_set_fill_color(dsc, color);
        lv_draw_vector_dsc_set_stroke_opa(dsc, LV_OPA_0);
        lv_draw_vector_dsc_add_path(dsc, path);
        lv_draw_vector(dsc);
        lv_draw_vector_dsc_delete(dsc);
    }
    layer->_clip_area = saved;
}

// The stroke of the path in `color`, as the view sets it (width, join, cap, dash).
// lv_draw_vector_dsc_create takes the clip of the layer as its scissor: call this with the layer's own clip in place.
void stroke_path(lv_layer_t* layer, lv_vector_path_t* path, ShapeView& s, lv_color_t color)
{
    lv_draw_vector_dsc_t* dsc = lv_draw_vector_dsc_create(layer);
    lv_draw_vector_dsc_set_fill_opa(dsc, LV_OPA_0);
    lv_draw_vector_dsc_set_stroke_opa(dsc, LV_OPA_COVER);
    lv_draw_vector_dsc_set_stroke_color(dsc, color);
    lv_draw_vector_dsc_set_stroke_width(dsc, s.stroke_width);
    lv_draw_vector_dsc_set_stroke_join(dsc, s.join);
    lv_draw_vector_dsc_set_stroke_cap(dsc, s.cap);      // (butt but on a line: as LVGL's default)
    lv_draw_vector_dsc_set_stroke_miter_limit(dsc, 4);
    if(!s.dash.empty()) lv_draw_vector_dsc_set_stroke_dash(dsc, s.dash.data(), static_cast<uint16_t>(s.dash.size()));
    lv_draw_vector_dsc_add_path(dsc, path);
    lv_draw_vector(dsc);
    lv_draw_vector_dsc_delete(dsc);
}

// The recolor of the layer mixed into a colour (LVGL does not mix it into the colours of a vector dsc).
struct Tint {
    lv_color32_t rc;
    lv_color_t operator()(lv_color_t c) const
    {
        return rc.alpha ? lv_color_mix(lv_color_make(rc.red, rc.green, rc.blue), c, rc.alpha) : c;
    }
};

float arrow_length(const ShapeView& s) { return std::max(3 * s.stroke_width, 8.f); }
float arrow_width(const ShapeView& s) { return std::max(2.5f * s.stroke_width, 6.f); }

// An arrow head at the last point of `poly` along its last segment that is not of zero length. The polyline is
// shortened to the base of the head (so a wide line does not stick out past the tip). False: no such segment.
bool arrow_at_end(std::vector<lv_fpoint_t>& poly, const ShapeView& s, lv_fpoint_t tri[3])
{
    if(poly.size() < 2) return false;
    const lv_fpoint_t tip = poly.back();
    size_t i = poly.size() - 1;
    float len = 0, dx = 0, dy = 0;
    while(i > 0) {
        i--;
        dx = tip.x - poly[i].x;
        dy = tip.y - poly[i].y;
        len = std::sqrt(dx * dx + dy * dy);
        if(len > 1e-4f) break;
    }
    if(!(len > 1e-4f)) return false;
    dx /= len;
    dy /= len;
    const float l = arrow_length(s), hw = arrow_width(s) / 2;
    const lv_fpoint_t base{ tip.x - dx * l, tip.y - dy * l };
    tri[0] = tip;
    tri[1] = { base.x - dy * hw, base.y + dx * hw };
    tri[2] = { base.x + dy * hw, base.y - dx * hw };
    const float cut = std::min(l, len);          // (a segment shorter than the head: the line is gone, the head stays)
    poly.resize(i + 1);
    poly.push_back({ tip.x - dx * cut, tip.y - dy * cut });
    return true;
}

void draw_line(lv_layer_t* layer, ShapeView& s, const lv_area_t& a, const Tint& tinted)
{
    if(!s.has_stroke() || s.points.size() < 2) return;
    std::vector<lv_fpoint_t> poly;
    for(const lv_fpoint_t& p : s.points) poly.push_back({ static_cast<float>(a.x1) + p.x, static_cast<float>(a.y1) + p.y });
    lv_fpoint_t head_end[3], head_start[3];
    // both heads come from the points as they are; only then is the line shortened (a short segment with two heads
    // would else lose the start head: the end head leaves it no segment)
    bool has_end = false, has_start = false;
    lv_fpoint_t unused[3];
    if(s.arrow_end) {
        std::vector<lv_fpoint_t> copy = poly;
        has_end = arrow_at_end(copy, s, head_end);
    }
    if(s.arrow_start) {
        std::vector<lv_fpoint_t> copy(poly.rbegin(), poly.rend());
        has_start = arrow_at_end(copy, s, head_start);
    }
    if(has_end) arrow_at_end(poly, s, unused);
    if(has_start) {
        std::reverse(poly.begin(), poly.end());
        arrow_at_end(poly, s, unused);          // (a line that is gone already: no segment, nothing more to cut)
        std::reverse(poly.begin(), poly.end());
    }
    const lv_color_t color = tinted(*s.stroke);
    lv_vector_path_t* path = lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
    for(size_t i = 0; i < poly.size(); i++) {
        if(i == 0) lv_vector_path_move_to(path, &poly[i]);
        else lv_vector_path_line_to(path, &poly[i]);
    }
    stroke_path(layer, path, s, color);
    lv_vector_path_delete(path);

    const lv_area_t everywhere = { a.x1 - 0x4000, a.y1 - 0x4000, a.x2 + 0x4000, a.y2 + 0x4000 };
    for(int k = 0; k < 2; k++) {
        if(!(k == 0 ? has_end : has_start)) continue;
        const lv_fpoint_t* t = k == 0 ? head_end : head_start;
        lv_vector_path_t* head = lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
        lv_vector_path_move_to(head, &t[0]);
        lv_vector_path_line_to(head, &t[1]);
        lv_vector_path_line_to(head, &t[2]);
        lv_vector_path_close(head);
        fill_part(layer, head, color, everywhere);
        lv_vector_path_delete(head);
    }
}

void draw_shape(lv_event_t* e)
{
    auto* obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    auto* s = static_cast<ShapeView*>(lv_event_get_user_data(e));
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    // LVGL applies the opa of the object to the vector draw itself (the draw task carries the layer opa); the recolor it
    // does not (the colours are set on the vector dsc): a stale veil, or any recolor style, is mixed in here.
    const Tint tinted{ layer->recolor };      // (this object and its parents, as LVGL builds it for a draw event)

    if(s->kind == ShapeView::Kind::Line) {
        draw_line(layer, *s, a, tinted);
        return;
    }
    lv_vector_path_t* path = lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
    add_outline(path, *s, a);

    if(s->kind == ShapeView::Kind::Pie && (s->fill || s->empty_fill)) {
        // a pie: the level is a share of its sweep, from the start angle on (#688)
        const float level = s->level(), inset = s->has_stroke() ? s->stroke_width / 2 : 0;
        const float w = static_cast<float>(lv_area_get_width(&a)), h = static_cast<float>(lv_area_get_height(&a));
        const lv_fpoint_t c{ a.x1 + w / 2, a.y1 + h / 2 };
        const lv_area_t big_x = { a.x1 - 0x4000, a.y1 - 0x4000, a.x2 + 0x4000, a.y2 + 0x4000 };
        auto slice = [&](lv_color_t color, float from, float sweep) {
            if(!(w - 2 * inset > 0 && h - 2 * inset > 0) || !(sweep > 0)) return;
            lv_vector_path_t* p = lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
            append_pie(p, c, w / 2 - inset, h / 2 - inset, from, sweep);
            fill_part(layer, p, color, big_x);
            lv_vector_path_delete(p);
        };
        // (a full circle at a level below 1: the slices of it, each with its sides to the centre)
        const float done = level >= 1 ? s->sweep : std::min(s->sweep, 359.99f) * level;
        if(s->empty_fill && level < 1) slice(tinted(*s->empty_fill), s->start_angle + done, std::min(s->sweep, 359.99f) - done);
        if(s->fill && level > 0) slice(tinted(*s->fill), s->start_angle, done);
    }
    else if(s->fill || s->empty_fill) {
        // the level counts against the box inside the stroke (rect / ellipse) or the box of the points (polygon),
        // along y (from the bottom or the top) or x (from the left or the right)
        using From = ShapeView::From;
        const bool across = s->from == From::Left || s->from == From::Right;
        int32_t lo, hi;      // hi is one past the last row / column
        if(s->kind == ShapeView::Kind::Polygon) {
            float x1, y1, x2, y2;
            s->points_box(x1, y1, x2, y2);
            lo = (across ? a.x1 : a.y1) + static_cast<int32_t>(std::floor(across ? x1 : y1));
            hi = (across ? a.x1 : a.y1) + static_cast<int32_t>(std::ceil(across ? x2 : y2));
        }
        else {
            const int32_t sw = s->has_stroke() ? static_cast<int32_t>(std::lround(s->stroke_width)) : 0;
            lo = (across ? a.x1 : a.y1) + sw;
            hi = (across ? a.x2 : a.y2) + 1 - sw;
        }
        const float level = s->level();
        const int32_t len = static_cast<int32_t>(std::lround(level * static_cast<float>(hi - lo)));
        // from the far side (bottom / right) the fill is [line, ...), from the near side (top / left) [..., line)
        const bool far = s->from == From::Bottom || s->from == From::Right;
        const int32_t line = far ? hi - len : lo + len;
        const lv_area_t big_x = { a.x1 - 0x4000, a.y1 - 0x4000, a.x2 + 0x4000, a.y2 + 0x4000 };
        // the part from `start` (inclusive) to the far side, or the part before `start`
        auto cut = [&](bool after, int32_t start) {
            lv_area_t r = big_x;
            int32_t& v1 = across ? r.x1 : r.y1;
            int32_t& v2 = across ? r.x2 : r.y2;
            if(after) v1 = start; else v2 = start - 1;
            return r;
        };
        // (at 0 the empty fill reaches the path edge past the level box too; at 1 the fill does)
        if(s->empty_fill && level < 1) fill_part(layer, path, tinted(*s->empty_fill), level > 0 ? cut(!far, line) : big_x);
        if(s->fill && level > 0) fill_part(layer, path, tinted(*s->fill), level < 1 ? cut(far, line) : big_x);
    }
    if(s->has_stroke()) stroke_path(layer, path, *s, tinted(*s->stroke));      // (the clip is the layer's again)
    lv_vector_path_delete(path);
}

// A polygon is drawn past its box (points outside it, the width of its stroke): one number for all sides.
void ext_draw_size(lv_event_t* e)
{
    auto* obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    auto* s = static_cast<ShapeView*>(lv_event_get_user_data(e));
    if(s->kind != ShapeView::Kind::Polygon && s->kind != ShapeView::Kind::Line) return;
    float x1, y1, x2, y2;
    s->points_box(x1, y1, x2, y2);
    const float over = std::max({ 0.f, -x1, -y1, x2 - static_cast<float>(lv_obj_get_width(obj)), y2 - static_cast<float>(lv_obj_get_height(obj)) });
    // a stroke reaches half its width; a miter join up to 4 half-widths (ThorVG's limit, as SVG) - 2 widths
    const float reach = s->has_stroke() ? (s->join == LV_VECTOR_STROKE_JOIN_MITER ? 2 * s->stroke_width : s->stroke_width / 2) : 0.f;
    // a line: a square cap reaches half a width past the end (diagonal: 0.71 widths), an arrow head its length
    float extra = 0;
    if(s->kind == ShapeView::Kind::Line && s->has_stroke()) {
        if(s->cap == LV_VECTOR_STROKE_CAP_SQUARE) extra = 0.71f * s->stroke_width;
        if(s->arrow_start || s->arrow_end) extra = std::max(extra, std::hypot(arrow_length(*s), arrow_width(*s) / 2));
    }
    const float total = std::min(over + std::max(reach, extra), 16000.f);
    auto* size = static_cast<int32_t*>(lv_event_get_param(e));
    *size = std::max(*size, static_cast<int32_t>(std::ceil(total)));
}

ShapeView* view_of(lv_obj_t* obj)
{
    if(!obj) return nullptr;
    const uint32_t n = lv_obj_get_event_count(obj);
    for(uint32_t i = 0; i < n; i++) {
        lv_event_dsc_t* d = lv_obj_get_event_dsc(obj, i);
        if(lv_event_dsc_get_cb(d) == draw_shape) return static_cast<ShapeView*>(lv_event_dsc_get_user_data(d));
    }
    return nullptr;
}

// "none" (or empty) = no colour
std::optional<lv_color_t> color_of(const json& w, const char* key, std::optional<lv_color_t> absent)
{
    if(!jhas(w, key)) return absent;
    const std::string c = jstr(w, key, "");
    if(c.empty() || c == "none") return std::nullopt;
    return parse_color(c, lv_color_black());
}

float finite(double v) { return std::isfinite(v) ? static_cast<float>(v) : 0.f; }

} // namespace

namespace {

lv_obj_t* build_vector(lv_obj_t* parent, const json& w, bool line)
{
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);

    auto* s = new ShapeView;
    const std::string kind = jstr(w, "shape", "rect");
    s->kind = line ? ShapeView::Kind::Line : kind == "ellipse" ? ShapeView::Kind::Ellipse : kind == "polygon" ? ShapeView::Kind::Polygon
            : kind == "pie" ? ShapeView::Kind::Pie : ShapeView::Kind::Rect;
    if(s->kind == ShapeView::Kind::Pie) {
        // from start_angle to end_angle, clockwise; the same angle (the default, 270 and 270: from the top) is the whole
        s->start_angle = finite(jnum(w, "start_angle", 270));
        const float end = finite(jnum(w, "end_angle", s->start_angle));
        float sweep = std::fmod(end - s->start_angle, 360.f);
        if(sweep <= 0) sweep += 360;
        s->sweep = sweep;
    }
    s->rx = std::max(0.f, finite(jnum(w, "rx", 0)));
    s->ry = std::max(0.f, finite(jnum(w, "ry", s->rx)));
    if(const json* pts = jget(w, "points"); pts && pts->is_array())
        for(const json& p : *pts)
            if(p.is_array() && p.size() >= 2) s->points.push_back({ finite(jscalar_to_number(p[0])), finite(jscalar_to_number(p[1])) });

    // (the stroke defaults to the text colour of the theme)
    const lv_color_t text = lv_obj_get_style_text_color(lv_obj_get_screen(obj), LV_PART_MAIN);
    if(!line) {
        s->own_fill = color_of(w, "fill", std::nullopt);
        s->own_empty_fill = color_of(w, "empty_fill", std::nullopt);
    }
    s->own_stroke = color_of(w, "stroke", text);
    s->fill = s->own_fill;
    s->empty_fill = s->own_empty_fill;
    s->stroke = s->own_stroke;
    s->stroke_width = std::max(0.f, finite(jnum(w, "stroke_width", line ? 2 : 1)));

    if(const json* d = jget(w, "stroke_dasharray"); d && d->is_array() && !d->empty()) {
        std::vector<float> dash;
        bool ok = true, any = false;
        for(const json& v : *d) {
            const double n = jscalar_to_number(v, -1);
            if(!std::isfinite(n) || n < 0) { ok = false; break; }
            if(n > 0) any = true;
            dash.push_back(static_cast<float>(n));
        }
        if(ok && any) {
            if(dash.size() % 2 == 1) dash.insert(dash.end(), dash.begin(), dash.end());   // as SVG: [5] = [5, 5]
            s->dash = std::move(dash);
        }
    }
    const std::string join = jstr(w, "stroke_linejoin", "miter");
    s->join = join == "round" ? LV_VECTOR_STROKE_JOIN_ROUND : join == "bevel" ? LV_VECTOR_STROKE_JOIN_BEVEL : LV_VECTOR_STROKE_JOIN_MITER;

    if(line) {
        const std::string cap = jstr(w, "stroke_linecap", "butt");
        s->cap = cap == "round" ? LV_VECTOR_STROKE_CAP_ROUND : cap == "square" ? LV_VECTOR_STROKE_CAP_SQUARE : LV_VECTOR_STROKE_CAP_BUTT;
        s->arrow_start = jstr(w, "marker_start", "none") == "arrow";
        s->arrow_end = jstr(w, "marker_end", "none") == "arrow";
    }

    s->min = finite(jnum(w, "min", 0));
    s->max = finite(jnum(w, "max", 100));
    s->value = jhas(w, "value") ? jnum(w, "value", s->max) : s->max;        // no value: full
    const std::string from = jstr(w, "fill_from", "bottom");
    s->from = from == "top" ? ShapeView::From::Top : from == "left" ? ShapeView::From::Left : from == "right" ? ShapeView::From::Right
                                                                                                             : ShapeView::From::Bottom;

    // a polygon or a line without a size is as big as its points (from 0, 0)
    if(s->kind == ShapeView::Kind::Polygon || s->kind == ShapeView::Kind::Line) {
        float x1, y1, x2, y2;
        s->points_box(x1, y1, x2, y2);
        if(!jhas(w, "w")) lv_obj_set_width(obj, std::max(1, static_cast<int>(std::ceil(x2))));
        if(!jhas(w, "h")) lv_obj_set_height(obj, std::max(1, static_cast<int>(std::ceil(y2))));
    }

    lv_obj_add_event_cb(obj, draw_shape, LV_EVENT_DRAW_MAIN, s);
    lv_obj_add_event_cb(obj, ext_draw_size, LV_EVENT_REFR_EXT_DRAW_SIZE, s);
    lv_obj_add_event_cb(obj, [](lv_event_t* e) { delete static_cast<ShapeView*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, s);
    lv_obj_refresh_ext_draw_size(obj);
    return obj;
}

} // namespace

lv_obj_t* build_shape(lv_obj_t* parent, const json& w) { return build_vector(parent, w, false); }
lv_obj_t* build_vector_line(lv_obj_t* parent, const json& w) { return build_vector(parent, w, true); }

bool is_vector_shape(lv_obj_t* obj) { return view_of(obj) != nullptr; }

void shape_set_value(lv_obj_t* obj, double v)
{
    if(ShapeView* s = view_of(obj)) {
        s->value = v;
        lv_obj_invalidate(obj);
    }
}

void shape_set_fill(lv_obj_t* obj, std::optional<lv_color_t> c, bool none)
{
    if(ShapeView* s = view_of(obj)) {
        s->fill = none ? std::nullopt : c ? c : s->own_fill;
        lv_obj_invalidate(obj);
    }
}

void shape_set_stroke(lv_obj_t* obj, std::optional<lv_color_t> c, bool none)
{
    if(ShapeView* s = view_of(obj)) {
        lv_obj_invalidate(obj);              // where the stroke is now: past the box too, before a smaller reach forgets it
        s->stroke = none ? std::nullopt : c ? c : s->own_stroke;
        lv_obj_refresh_ext_draw_size(obj);
        lv_obj_invalidate(obj);
    }
}

bool shape_fills(lv_obj_t* obj)
{
    const ShapeView* s = view_of(obj);
    return s && s->kind != ShapeView::Kind::Line && (s->fill || s->empty_fill);
}

} // namespace hml
