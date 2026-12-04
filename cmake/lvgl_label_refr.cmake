# Labels that wait for their text to be measured: one list for a display, not one display event for each label
# (issue 424: a screen with 9900 widgets took 4.6 s to build on a PC and 50 - 200 s on a Raspberry Pi 4).
#
# An LVGL 9.6 label whose text, size or style changed measures the text again after the next layout. It asks for
# that by adding an event callback of its own to the DISPLAY (lv_label_mark_need_refr_text():
# lv_display_add_event_cb(..., LV_EVENT_UPDATE_LAYOUT_COMPLETED, label)) and takes it away when it is called. So
# while L labels wait - every label of a screen that is being built, every label a language switch or a tag changed
# in this frame - the display has L callbacks, and EVERY event of the display (LV_EVENT_REFR_REQUEST for each
# "layout is dirty", LV_EVENT_INVALIDATE_AREA for each redraw request: about 16 for one widget that is built) walks
# all L of them, twice. Taking one away walks them again. That is L x L: half of the time of a large screen.
#
# It cannot be avoided from outside: the first layout of a screen gives every label its size, and a label whose size
# changed waits again - inside LVGL's own loop over the widgets. So the place itself is changed: the labels that wait
# are kept in an array that hangs on ONE callback of the display. The order in which they are refreshed, and when
# (LV_EVENT_UPDATE_LAYOUT_COMPLETED of their display; one marked meanwhile waits for the next), stay as they were.
#
# Run as a PATCH_COMMAND of the LVGL download (CMakeLists.txt), in the source folder. Does nothing when the file has
# it already; stops the build when LVGL changed so that a place is not found (look at it again then - a later LVGL
# may have solved it).

set(_file "${CMAKE_CURRENT_SOURCE_DIR}/src/widgets/label/lv_label.c")
if(DEFINED LVGL_SRC)
  set(_file "${LVGL_SRC}/src/widgets/label/lv_label.c")
endif()
file(READ "${_file}" _text)

string(FIND "${_text}" "hml_label_pending_add" _done)
if(NOT _done EQUAL -1)
  return()
endif()

# ---- the four places, as they are in LVGL 9.6.0
set(_proto "static void update_layout_completed_cb(lv_event_t * e);\n")

set(_destructor [=[
    lv_display_t * disp = lv_obj_get_display(obj);
    lv_display_remove_event_cb_with_user_data(disp, update_layout_completed_cb, obj);
}
]=])

set(_mark [=[
    if(!label->need_refr_text) {
        label->need_refr_text = true;
        lv_display_t * disp = lv_obj_get_display(obj);
        lv_display_add_event_cb(disp, update_layout_completed_cb, LV_EVENT_UPDATE_LAYOUT_COMPLETED, obj);
    }
]=])

set(_cb [=[
static void update_layout_completed_cb(lv_event_t * e)
{
    LV_ASSERT(e != NULL);
    lv_obj_t * obj = lv_event_get_user_data(e);
    lv_label_t * label = (lv_label_t *)obj;

    lv_display_t * disp = lv_obj_get_display(obj);
    lv_display_remove_event_cb_with_user_data(disp, update_layout_completed_cb, obj);
    if(!label->need_refr_text) return;
    label->need_refr_text = false;
    lv_label_refr_text(obj);
}
]=])

foreach(_part _proto _destructor _mark _cb)
  string(FIND "${_text}" "${${_part}}" _at)
  if(_at EQUAL -1)
    message(FATAL_ERROR "lvgl_label_refr.cmake: lv_label.c of this LVGL is not as expected (${_part}) - look at cmake/lvgl_label_refr.cmake again")
  endif()
endforeach()

# ---- what they become
set(_proto_new [=[
static void update_layout_completed_cb(lv_event_t * e);
static void hml_label_pending_add(lv_obj_t * obj);
static void hml_label_pending_remove(lv_obj_t * obj);
]=])

set(_destructor_new [=[
    hml_label_pending_remove(obj);
}
]=])

set(_mark_new [=[
    if(!label->need_refr_text) {
        label->need_refr_text = true;
        hml_label_pending_add(obj);
    }
]=])

set(_cb_new [=[
/* Tsukuraku (cmake/lvgl_label_refr.cmake): the labels of a display that wait for their text to be measured after the
 * next layout. LVGL added an event callback to the display for each of them: every event of the display then walked
 * all of them (a screen of 10 000 widgets: half of its build time). One callback and this list instead. */
typedef struct {
    lv_obj_t ** items;      /* in the order they were marked; NULL: deleted meanwhile */
    uint32_t cnt;
    uint32_t cap;
    uint32_t head;          /* nothing but NULL before this one */
    lv_obj_t ** busy;       /* the ones that are being refreshed now */
    uint32_t busy_cnt;
} hml_label_pending_t;

static void hml_label_pending_delete_cb(lv_event_t * e)
{
    /* the display goes: its event list is emptied next, then its screens are deleted - their labels find no list */
    hml_label_pending_t * p = lv_event_get_user_data(e);
    lv_free(p->items);
    lv_free(p);
}

static hml_label_pending_t * hml_label_pending_of(lv_display_t * disp, bool create)
{
    if(disp == NULL) return NULL;
    uint32_t n = lv_display_get_event_count(disp);
    uint32_t i;
    for(i = 0; i < n; i++) {
        lv_event_dsc_t * dsc = lv_display_get_event_dsc(disp, i);
        if(dsc && lv_event_dsc_get_cb(dsc) == update_layout_completed_cb) return lv_event_dsc_get_user_data(dsc);
    }
    if(!create) return NULL;
    hml_label_pending_t * p = lv_malloc_zeroed(sizeof(hml_label_pending_t));
    LV_ASSERT_MALLOC(p);
    if(p == NULL) return NULL;
    lv_display_add_event_cb(disp, update_layout_completed_cb, LV_EVENT_UPDATE_LAYOUT_COMPLETED, p);
    lv_display_add_event_cb(disp, hml_label_pending_delete_cb, LV_EVENT_DELETE, p);
    return p;
}

static void hml_label_pending_add(lv_obj_t * obj)
{
    hml_label_pending_t * p = hml_label_pending_of(lv_obj_get_display(obj), true);
    if(p == NULL) return;
    if(p->cnt == p->cap) {
        uint32_t cap = p->cap ? p->cap * 2 : 16;
        lv_obj_t ** items = lv_realloc(p->items, cap * sizeof(lv_obj_t *));
        LV_ASSERT_MALLOC(items);
        if(items == NULL) return;
        p->items = items;
        p->cap = cap;
    }
    p->items[p->cnt++] = obj;
}

/* A label is deleted: it waits no longer. */
static void hml_label_pending_remove(lv_obj_t * obj)
{
    lv_label_t * label = (lv_label_t *)obj;
    if(!label->need_refr_text) return;
    hml_label_pending_t * p = hml_label_pending_of(lv_obj_get_display(obj), false);
    if(p == NULL) return;
    uint32_t i;
    /* (a screen deletes its labels in the order they were made: the one looked for is at the head) */
    while(p->head < p->cnt && p->items[p->head] == NULL) p->head++;
    for(i = p->head; i < p->cnt; i++) {
        if(p->items[i] == obj) {
            p->items[i] = NULL;
            return;
        }
    }
    for(i = 0; i < p->busy_cnt; i++) {
        if(p->busy[i] == obj) {
            p->busy[i] = NULL;
            return;
        }
    }
}

static void update_layout_completed_cb(lv_event_t * e)
{
    LV_ASSERT(e != NULL);
    hml_label_pending_t * p = lv_event_get_user_data(e);
    if(p == NULL || p->busy || p->cnt == 0) return;

    /* the ones marked up to now; one that is marked while these are refreshed waits for the next layout */
    lv_obj_t ** items = p->items;
    uint32_t cnt = p->cnt;
    uint32_t i;
    p->busy = items;
    p->busy_cnt = cnt;
    p->items = NULL;
    p->cnt = 0;
    p->cap = 0;
    p->head = 0;
    for(i = 0; i < cnt; i++) {
        lv_obj_t * obj = items[i];
        if(obj == NULL) continue;
        lv_label_t * label = (lv_label_t *)obj;
        if(!label->need_refr_text) continue;
        label->need_refr_text = false;
        lv_label_refr_text(obj);
    }
    p->busy = NULL;
    p->busy_cnt = 0;
    lv_free(items);
}
]=])

string(REPLACE "${_proto}" "${_proto_new}" _text "${_text}")
string(REPLACE "${_destructor}" "${_destructor_new}" _text "${_text}")
string(REPLACE "${_mark}" "${_mark_new}" _text "${_text}")
string(REPLACE "${_cb}" "${_cb_new}" _text "${_text}")
file(WRITE "${_file}" "${_text}")
message(STATUS "lvgl_label_refr.cmake: one list of waiting labels for a display in ${_file}")
