// SPIKE (#542), throwaway: a "shape" widget on ThorVG (see shape_spike.cpp)
#pragma once
#include "lvgl.h"
#include "jsonutil.hpp"

#if LV_USE_VECTOR_GRAPHIC
namespace hml {
lv_obj_t* build_shape_spike(lv_obj_t* parent, const json& w);
void shape_spike_set_level(lv_obj_t* obj, double level);
}
#endif
