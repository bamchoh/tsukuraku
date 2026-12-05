# lv_indev_delete() leaves lv_indev_active() pointing at the input device it has just freed (review 5 SEC2).
#
# LVGL 9.6 remembers the input device it read last (indev_act) and never forgets it: lv_indev_active() gives it to
# anybody who asks, also long after the read. The runtime asks in many places ("nothing more of this press":
# lv_indev_wait_release(lv_indev_active()) when a screen is shown, a keypad opens, a dialog closes ...). When that
# device was deleted in the meantime - the pointer of a remote viewer when remote viewing is switched off or its
# settings are applied, a pointer of a test - the answer is freed memory, and wait_release writes into it.
#
# So the place itself is changed: an input device that is deleted is forgotten. (Deleting a device from inside one
# of its own events is another matter - LVGL goes on with the pointer it holds: the runtime does not do that, see
# VncServer::stop.)
#
# Run as a PATCH_COMMAND of the LVGL download (CMakeLists.txt), in the source folder. Does nothing when the file has
# it already; stops the build when LVGL changed so that the place is not found (look at it again then - a later LVGL
# may have solved it).

set(_file "${CMAKE_CURRENT_SOURCE_DIR}/src/indev/lv_indev.c")
if(DEFINED LVGL_SRC)
  set(_file "${LVGL_SRC}/src/indev/lv_indev.c")
endif()
file(READ "${_file}" _text)

string(FIND "${_text}" "hml: a deleted input device is forgotten" _done)
if(NOT _done EQUAL -1)
  return()
endif()

set(_free [=[
    /*Free the memory of the input device*/
    lv_free(indev);
]=])
set(_free_new [=[
    /* hml: a deleted input device is forgotten (lv_indev_active() gave the freed pointer) */
    if(indev_act == indev) {
        indev_act = NULL;
        indev_obj_act = NULL;
    }

    /*Free the memory of the input device*/
    lv_free(indev);
]=])

string(FIND "${_text}" "${_free}" _at)
if(_at EQUAL -1)
  message(FATAL_ERROR "lvgl_indev_delete.cmake: lv_indev.c of this LVGL is not as expected (lv_indev_delete) - look at cmake/lvgl_indev_delete.cmake again")
endif()
string(REPLACE "${_free}" "${_free_new}" _text "${_text}")
file(WRITE "${_file}" "${_text}")
message(STATUS "lvgl_indev_delete.cmake: a deleted input device is forgotten (${_file})")
