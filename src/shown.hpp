// Whether a widget is on what is seen now: the active screen, or a popup that is open.
#pragma once
#include "lvgl.h"

// Widgets that read logs or tags on a timer only work while they are seen. A popup is not a screen:
// it is built on the top layer and hidden while closed, so "on the active screen" alone left the
// widgets of a popup (a table of tag values, a chart ...) never updated.
inline bool hml_widget_shown(lv_obj_t* obj)
{
    if(!obj) return false;
    lv_obj_t* scr = lv_obj_get_screen(obj);
    if(scr == lv_screen_active()) return true;
    if(scr != lv_layer_top()) return false;
    for(lv_obj_t* o = obj; o; o = lv_obj_get_parent(o))
        if(lv_obj_is_hidden(o)) return false;
    return true;
}
