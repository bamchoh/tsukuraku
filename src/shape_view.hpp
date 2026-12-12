// A vector shape drawn by ThorVG (issue #542):
//
//   { "type": "shape", "shape": "rect" | "ellipse" | "polygon" | "pie", "x": 10, "y": 10, "w": 100, "h": 60,
//     "start_angle": 270, "end_angle": 0,  // pie: degrees, 0 = right, clockwise; the same angle (default) = the whole ellipse;
//                                         // its fill level is a share of the sweep from start_angle
//     "rx": 8, "ry": 8,                  // rect: round corners (ry defaults to rx)
//     "points": [[0,0],[100,0],[50,60]], // polygon, in the widget's own coordinates (w / h default to their bounding box)
//     "fill": "#2196f3",                 // default none
//     "empty_fill": "#e0e0e0",           // the part above the fill level, default none
//     "stroke": "#000000",               // default the text colour of the theme; "none" = no outline
//     "stroke_width": 2, "stroke_dasharray": [6, 4], "stroke_linejoin": "miter" | "round" | "bevel",
//     "min": 0, "max": 100, "value": 40 }   // the fill level: the bottom part up to (value - min) / (max - min)
//
// The level is a share of the height, not of the volume. Without a value the shape is full.
#pragma once
#include <optional>
#include "lvgl.h"
#include "jsonutil.hpp"

namespace hml {

lv_obj_t* build_shape(lv_obj_t* parent, const json& w);
// A "line": a polyline of "points" with stroke / stroke_width (2) / stroke_dasharray / stroke_linecap / stroke_linejoin,
// and marker_start / marker_end ("arrow": a filled head along the first / last segment that is not of zero length).
lv_obj_t* build_vector_line(lv_obj_t* parent, const json& w);
// A shape (or a ThorVG line built here).
bool is_vector_shape(lv_obj_t* obj);
// The fill level input (clamped by min / max; no number counts as 0).
void shape_set_value(lv_obj_t* obj, double v);
// The colours now; nullopt = the JSON's own, none = no paint at all ("none" in a bind map).
void shape_set_fill(lv_obj_t* obj, std::optional<lv_color_t> c, bool none = false);
void shape_set_stroke(lv_obj_t* obj, std::optional<lv_color_t> c, bool none = false);
// Is there a fill now ("fill" or "empty_fill" not none, as coloured at this moment).
bool shape_fills(lv_obj_t* obj);

} // namespace hml
