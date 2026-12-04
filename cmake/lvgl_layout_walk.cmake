# A layout update goes only where something is to be laid out, not through every widget of the screen (issue 424).
#
# lv_obj_update_layout() of LVGL 9.6 walks the whole screen whenever anything on it is marked (layout_update_core()
# calls itself for every child and only then looks whether the widget is marked). That is fine once a frame. But a
# text area calls lv_obj_update_layout() itself, several times, whenever its text or its cursor is set
# (lv_textarea_set_cursor_pos, lv_textarea_scroll_to_cursor_pos ...) - so building a screen of N data displays walked
# N widgets about ten times for each of them, and so did every new value while it runs: 2000 numeric displays took
# 6 s to open on a Raspberry Pi 4, 4000 took 27 s. A meter asks for its size the same way when it is built.
#
# The walk cannot be shortened from outside (the calls are inside LVGL's widgets). So each widget gets one more bit:
# "something below me, or I, is marked". lv_obj_mark_layout_as_dirty() sets it on the widget and on its parents up to
# the first that has it already; the walk enters a child only when the child has it. What is laid out, and in which
# order, stays as it was - the widgets that are skipped are the ones for which the walk did nothing.
#
# Run as a PATCH_COMMAND of the LVGL download (CMakeLists.txt), in the source folder. Does nothing when the files
# have it already; stops the build when LVGL changed so that a place is not found (look at it again then).

set(_src "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
if(DEFINED LVGL_SRC)
  set(_src "${LVGL_SRC}/src/core")
endif()
file(READ "${_src}/lv_obj_private.h" _h)
file(READ "${_src}/lv_obj_pos.c" _c)

string(FIND "${_c}" "hml_layout_below" _done_c)
string(FIND "${_h}" "hml_layout_below" _done_h)
if(NOT _done_c EQUAL -1 AND NOT _done_h EQUAL -1)
  return()
endif()
if(NOT _done_c EQUAL -1 OR NOT _done_h EQUAL -1)
  message(FATAL_ERROR "lvgl_layout_walk.cmake: only one of lv_obj_private.h / lv_obj_pos.c is changed - delete the LVGL download (build/_deps/lvgl-*) and build again")
endif()

# ---- the places, as they are in LVGL 9.6.0
set(_bit "    uint16_t layout_inv : 1;\n")

set(_proto "static void layout_update_core(lv_obj_t * obj);\n")

set(_mark [=[
    obj->layout_inv = 1;

    /*Mark the screen as dirty too to mark that there is something to do on this screen*/
]=])

set(_readjust "    obj->readjust_scroll_after_layout = 1;\n")

set(_walk [=[
static void layout_update_core(lv_obj_t * obj)
{
    uint32_t i;
    uint32_t child_cnt = lv_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        lv_obj_t * child = obj->spec_attr->children[i];
        layout_update_core(child);
    }
]=])

foreach(_part _proto _mark _readjust _walk)
  string(FIND "${_c}" "${${_part}}" _at)
  if(_at EQUAL -1)
    message(FATAL_ERROR "lvgl_layout_walk.cmake: lv_obj_pos.c of this LVGL is not as expected (${_part}) - look at cmake/lvgl_layout_walk.cmake again")
  endif()
endforeach()
string(FIND "${_h}" "${_bit}" _at)
if(_at EQUAL -1)
  message(FATAL_ERROR "lvgl_layout_walk.cmake: lv_obj_private.h of this LVGL is not as expected - look at cmake/lvgl_layout_walk.cmake again")
endif()

# ---- what they become
set(_bit_new [=[
    uint16_t layout_inv : 1;
    /* Tsukuraku (cmake/lvgl_layout_walk.cmake): this widget or one below it waits for a layout update
     * (layout_inv or readjust_scroll_after_layout). Set: every parent up to the screen has it too. */
    uint16_t hml_layout_below : 1;
]=])

set(_proto_new [=[
static void layout_update_core(lv_obj_t * obj);
static void hml_layout_below_mark(lv_obj_t * obj);
]=])

set(_mark_new [=[
    obj->layout_inv = 1;
    hml_layout_below_mark(obj);

    /*Mark the screen as dirty too to mark that there is something to do on this screen*/
]=])

set(_readjust_new [=[
    obj->readjust_scroll_after_layout = 1;
    hml_layout_below_mark(obj);
]=])

set(_walk_new [=[
/* Tsukuraku (cmake/lvgl_layout_walk.cmake): the way from the screen down to `obj` is marked, so that the layout update
 * finds it without looking at every widget. (The widget itself always, its parents up to the first that is marked:
 * a widget that was given another parent brings its own mark with it.) */
static void hml_layout_below_mark(lv_obj_t * obj)
{
    obj->hml_layout_below = 1;
    lv_obj_t * p = obj->parent;
    while(p && !p->hml_layout_below) {
        p->hml_layout_below = 1;
        p = p->parent;
    }
}

static void layout_update_core(lv_obj_t * obj)
{
    uint32_t i;
    uint32_t child_cnt = lv_obj_get_child_count(obj);
    /* (taken off before the children: what is marked from here on - by a child, by the layout of this widget - puts
     * it back, for the next pass of lv_obj_update_layout) */
    obj->hml_layout_below = 0;
    for(i = 0; i < child_cnt; i++) {
        lv_obj_t * child = obj->spec_attr->children[i];
        if(child->hml_layout_below) layout_update_core(child);
    }
]=])

string(REPLACE "${_bit}" "${_bit_new}" _h "${_h}")
string(REPLACE "${_proto}" "${_proto_new}" _c "${_c}")
string(REPLACE "${_mark}" "${_mark_new}" _c "${_c}")
string(REPLACE "${_readjust}" "${_readjust_new}" _c "${_c}")
string(REPLACE "${_walk}" "${_walk_new}" _c "${_c}")
file(WRITE "${_src}/lv_obj_private.h" "${_h}")
file(WRITE "${_src}/lv_obj_pos.c" "${_c}")
message(STATUS "lvgl_layout_walk.cmake: the layout update goes only where something is marked (${_src}/lv_obj_pos.c)")
