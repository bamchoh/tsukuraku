// SPIKE (#542), throwaway: a "shape" widget drawn with LVGL's vector API on ThorVG.
// Built only with cmake -DHML_THORVG=ON. Measures size, build time and drawing speed; not the design.
//
//   { "type": "shape", "x": 10, "y": 10, "w": 100, "h": 60,
//     "shape": "rect" | "ellipse" | "polygon",
//     "rx": 8,                          // rect: round corners
//     "points": [[0,0],[100,0],[50,60]], // polygon, in the widget's own coordinates
//     "fill": "#2196f3", "stroke": "#000", "stroke_width": 2,
//     "stroke_dasharray": [6, 4],
//     "fill_level": 40 }                // 0..100: only the bottom part is filled (a tank)
#include "shape_spike.hpp"
#if LV_USE_VECTOR_GRAPHIC
#include "src/draw/lv_draw_private.h"
#include "src/misc/lv_area_private.h"
#include "ui.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace hml {
namespace {

struct Shape {
    enum Kind { Rect, Ellipse, Polygon } kind = Rect;
    float rx = 0;
    std::vector<lv_fpoint_t> points;
    bool has_fill = false, has_stroke = false;
    lv_color_t fill{}, stroke{};
    float stroke_width = 1;
    std::vector<float> dash;
    float level = 100;
};

void add_outline(lv_vector_path_t* path, const Shape& s, const lv_area_t& a, float inset)
{
    const float x = static_cast<float>(a.x1), y = static_cast<float>(a.y1);
    const float w = static_cast<float>(lv_area_get_width(&a)), h = static_cast<float>(lv_area_get_height(&a));
    switch(s.kind) {
    case Shape::Rect:
        lv_vector_path_append_rectangle(path, x + inset, y + inset, w - 2 * inset, h - 2 * inset, s.rx, s.rx);
        break;
    case Shape::Ellipse: {
        const lv_fpoint_t c{ x + w / 2, y + h / 2 };
        lv_vector_path_append_circle(path, &c, w / 2 - inset, h / 2 - inset);
        break;
    }
    case Shape::Polygon:
        for(size_t i = 0; i < s.points.size(); i++) {
            const lv_fpoint_t p{ x + s.points[i].x, y + s.points[i].y };
            if(i == 0) lv_vector_path_move_to(path, &p);
            else lv_vector_path_line_to(path, &p);
        }
        if(!s.points.empty()) lv_vector_path_close(path);
        break;
    }
}

void draw_shape(lv_event_t* e)
{
    auto* obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    auto* s = static_cast<Shape*>(lv_event_get_user_data(e));
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    const float inset = s->has_stroke && s->kind != Shape::Polygon ? s->stroke_width / 2 : 0;

    lv_vector_path_t* path = lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
    add_outline(path, *s, a, inset);
    lv_draw_vector_dsc_t* dsc = lv_draw_vector_dsc_create(layer);

    if(s->has_fill && s->level > 0) {
        // the fill level: the fill only below the level line, by narrowing the layer's clip for this path
        const lv_area_t clip_saved = layer->_clip_area;
        if(s->level < 100) {
            const int32_t h = lv_area_get_height(&a);
            lv_area_t below = a;
            below.y1 = a.y2 + 1 - static_cast<int32_t>(h * s->level / 100.0f);
            lv_area_intersect(&layer->_clip_area, &clip_saved, &below);
        }
        lv_draw_vector_dsc_set_fill_color(dsc, s->fill);
        lv_draw_vector_dsc_set_stroke_opa(dsc, LV_OPA_0);
        lv_draw_vector_dsc_add_path(dsc, path);
        // (one lv_draw_vector for the fill: a stroke in the same call came out clipped to the level too)
        lv_draw_vector(dsc);
        lv_draw_vector_dsc_delete(dsc);
        layer->_clip_area = clip_saved;
        dsc = lv_draw_vector_dsc_create(layer);   // (takes the layer's clip as its scissor: after the restore)
    }
    if(s->has_stroke) {
        lv_draw_vector_dsc_set_fill_opa(dsc, LV_OPA_0);
        lv_draw_vector_dsc_set_stroke_opa(dsc, LV_OPA_COVER);
        lv_draw_vector_dsc_set_stroke_color(dsc, s->stroke);
        lv_draw_vector_dsc_set_stroke_width(dsc, s->stroke_width);
        if(!s->dash.empty()) lv_draw_vector_dsc_set_stroke_dash(dsc, s->dash.data(), static_cast<uint16_t>(s->dash.size()));
        lv_draw_vector_dsc_add_path(dsc, path);
    }
    lv_draw_vector(dsc);
    lv_draw_vector_dsc_delete(dsc);
    lv_vector_path_delete(path);
}

} // namespace

void shape_spike_bench_start();

lv_obj_t* build_shape_spike(lv_obj_t* parent, const json& w)
{
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);

    auto* s = new Shape;
    const std::string kind = jstr(w, "shape", "rect");
    s->kind = kind == "ellipse" ? Shape::Ellipse : kind == "polygon" ? Shape::Polygon : Shape::Rect;
    s->rx = static_cast<float>(jnum(w, "rx", 0));
    if(const json* pts = jget(w, "points"); pts && pts->is_array())
        for(const json& p : *pts)
            if(p.is_array() && p.size() >= 2)
                s->points.push_back({ static_cast<float>(jscalar_to_number(p[0])), static_cast<float>(jscalar_to_number(p[1])) });
    if(const std::string f = jstr(w, "fill", ""); !f.empty() && f != "none") { s->has_fill = true; s->fill = parse_color(f, lv_color_black()); }
    if(const std::string st = jstr(w, "stroke", ""); !st.empty() && st != "none") { s->has_stroke = true; s->stroke = parse_color(st, lv_color_black()); }
    s->stroke_width = static_cast<float>(jnum(w, "stroke_width", 1));
    if(const json* d = jget(w, "stroke_dasharray"); d && d->is_array())
        for(const json& v : *d) s->dash.push_back(static_cast<float>(jscalar_to_number(v)));
    s->level = static_cast<float>(jnum(w, "fill_level", 100));

    lv_obj_add_event_cb(obj, draw_shape, LV_EVENT_DRAW_MAIN, s);
    shape_spike_bench_start();
    lv_obj_add_event_cb(obj, [](lv_event_t* e) { delete static_cast<Shape*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, s);
    return obj;
}

void shape_spike_set_level(lv_obj_t* obj, double level)
{
    for(uint32_t i = 0; i < lv_obj_get_event_count(obj); i++) {
        lv_event_dsc_t* d = lv_obj_get_event_dsc(obj, i);
        if(lv_event_dsc_get_cb(d) == draw_shape) {
            static_cast<Shape*>(lv_event_dsc_get_user_data(d))->level = static_cast<float>(level);
            lv_obj_invalidate(obj);
        }
    }
}

namespace {
// HML_SPIKE_BENCH=1: every 16 ms move the level of every shape (fill_level) and every bar on the screen,
// and print the mean / max time of a display refresh (REFR_START .. REFR_READY) every 5 s.
struct Bench { uint32_t t0 = 0, n = 0, sum = 0, max = 0, frame = 0, last_print = 0; };
Bench bench;

void bench_walk(lv_obj_t* o, double& phase)
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t* c = lv_obj_get_child(o, static_cast<int32_t>(i));
        const double v = 50 + 45 * std::sin(bench.frame * 0.05 + phase);
        phase += 0.7;
        if(lv_obj_check_type(c, &lv_bar_class)) lv_bar_set_value(c, static_cast<int32_t>(v), LV_ANIM_OFF);
        else shape_spike_set_level(c, v);
        bench_walk(c, phase);
    }
}
} // namespace

void shape_spike_bench_start()
{
    static bool started = false;
    if(started || !std::getenv("HML_SPIKE_BENCH")) return;
    started = true;
    lv_display_t* disp = lv_display_get_default();
    lv_display_add_event_cb(disp, [](lv_event_t*) { bench.t0 = lv_tick_get(); }, LV_EVENT_REFR_START, nullptr);
    lv_display_add_event_cb(disp, [](lv_event_t*) {
        const uint32_t d = lv_tick_elaps(bench.t0);
        bench.n++; bench.sum += d; if(d > bench.max) bench.max = d;
        if(lv_tick_elaps(bench.last_print) >= 5000) {
            std::fprintf(stderr, "SPIKE-BENCH refreshes=%u mean=%.2f ms max=%u ms\n", bench.n, bench.n ? double(bench.sum) / bench.n : 0.0, bench.max);
            bench = Bench{ 0, 0, 0, 0, bench.frame, lv_tick_get() };
        }
    }, LV_EVENT_REFR_READY, nullptr);
    lv_timer_create([](lv_timer_t*) {
        bench.frame++;
        double phase = 0;
        bench_walk(lv_screen_active(), phase);
    }, 16, nullptr);
}

} // namespace hml
#endif
