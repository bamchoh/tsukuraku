# A long text without a space froze the HMI when a label showed it (review 5 FR9: 30 000 characters 0.6 s, 100 000 6 s,
# 300 000 54 s; with spaces 70 ms).
#
# lv_text_get_next_word() walks a word to its end "regardless if it fits or not" - for every line of the label again,
# from where that line starts: the time grows with the square of the length. Once a letter did not fit, the rest of the
# word changes nothing about what the function returns (the word does not fit: 0, or the place of that letter), unless
# LV_TXT_LINE_BREAK_LONG_LEN is used - then only whether the word is "long" and has enough letters after the break,
# which is known a few letters later. The walk ends there.
#
# Run as a step of the PATCH_COMMAND of the LVGL download (CMakeLists.txt), in the source folder. Does nothing when
# the file has it already; stops the build when LVGL changed so that the place is not found (look at it again then).
set(_file "${CMAKE_CURRENT_SOURCE_DIR}/src/misc/lv_text.c")
if(DEFINED LVGL_SRC)
  set(_file "${LVGL_SRC}/src/misc/lv_text.c")
endif()
file(READ "${_file}" _text)

string(FIND "${_text}" "hml_long_word" _done)
if(NOT _done EQUAL -1)
  return()
endif()

set(_anchor [=[
        /*Update the output width*/
        if(word_w_ptr != NULL && break_index == NO_BREAK_FOUND) *word_w_ptr = cur_w;
]=])
string(FIND "${_text}" "${_anchor}" _at)
string(FIND "${_text}" "/*Obtain the full word, regardless if it fits or not in max_width*/" _at_loop)
if(_at EQUAL -1 OR _at_loop EQUAL -1 OR _at LESS _at_loop)
  message(FATAL_ERROR "lvgl_long_word.cmake: lv_text.c of this LVGL is not as expected - look at cmake/lvgl_long_word.cmake again")
endif()

set(_stop [=[
        /* Tsukuraku (cmake/lvgl_long_word.cmake, hml_long_word): the word does not fit, and the letters after this one
         * change nothing about the answer - do not walk a word of 100 000 letters to its end for every line. */
#if LV_TXT_LINE_BREAK_LONG_LEN > 0
        if(break_index != NO_BREAK_FOUND && word_len >= (uint32_t)LV_TXT_LINE_BREAK_LONG_LEN &&
           word_len - break_letter_count >= (uint32_t)LV_TXT_LINE_BREAK_LONG_POST_MIN_LEN) break;
#else
        if(break_index != NO_BREAK_FOUND) break;
#endif
]=])

string(REPLACE "${_anchor}" "${_stop}${_anchor}" _text "${_text}")
file(WRITE "${_file}" "${_text}")
message(STATUS "lvgl_long_word.cmake: a word that does not fit is not walked to its end (${_file})")
