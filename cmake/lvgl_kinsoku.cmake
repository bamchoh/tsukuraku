# Japanese / Chinese line breaking for LVGL (review 3 U14: a wrapped Japanese text put "。" or "、" at the start of a line).
#
# LVGL takes every CJK character for a word of its own (lv_text_get_next_word(): "Found a word for single letter,
# usually true for CJK"), so a line may break before any of them - also before a closing mark, which Japanese and
# Chinese never do (kinsoku shori). LVGL has no setting and no hook for this, and a text cannot be marked up to keep
# two characters together (every CJK character ends its word whatever follows). So the rule is put where LVGL breaks:
# no break before a closing mark, a small kana or the long vowel mark, and none after an opening mark. The pair then
# moves to the next line together, as in a book.
#
# Run as the PATCH_COMMAND of the LVGL download (CMakeLists.txt), in the source folder. Does nothing when the file
# has it already; stops the build when LVGL changed so that the place is not found (look at it again then).

set(_file "${CMAKE_CURRENT_SOURCE_DIR}/src/misc/lv_text.c")
if(DEFINED LVGL_SRC)
  set(_file "${LVGL_SRC}/src/misc/lv_text.c")
endif()
file(READ "${_file}" _text)

string(FIND "${_text}" "hml_no_break_between" _done)
if(NOT _done EQUAL -1)
  return()
endif()

set(_anchor_fn "static uint32_t lv_text_get_next_word(const char * txt, const lv_font_t * font,")
set(_anchor_if "else if(lv_text_is_a_word(letter_next) || lv_text_is_a_word(letter)) {")
string(FIND "${_text}" "${_anchor_fn}" _at_fn)
string(FIND "${_text}" "${_anchor_if}" _at_if)
if(_at_fn EQUAL -1 OR _at_if EQUAL -1)
  message(FATAL_ERROR "lvgl_kinsoku.cmake: lv_text.c of this LVGL is not as expected - look at cmake/lvgl_kinsoku.cmake again")
endif()

set(_fn [=[
/* Tsukuraku (cmake/lvgl_kinsoku.cmake): the line breaking rules of Japanese and Chinese (kinsoku). No break between
 * a and b when b may not start a line (a closing mark, a small kana, the long vowel mark) or a may not end one (an
 * opening mark). */
static bool hml_no_break_between(uint32_t a, uint32_t b)
{
    static const uint32_t no_start[] = {
        0x3001, 0x3002, 0xFF0C, 0xFF0E, 0x30FB, 0xFF1A, 0xFF1B, 0xFF1F, 0xFF01, 0x30FC,           /* ideographic comma, full stop, fullwidth , . : ; ? !, middle dot, long vowel mark */
        0xFF09, 0x300D, 0x300F, 0x3011, 0x3015, 0x3009, 0x300B, 0x3019, 0x3017, 0xFF5D, 0xFF3D, /* closing brackets and quotes */
        0x309D, 0x309E, 0x30FD, 0x30FE, 0x3005, 0x301C, 0x2026, 0x2025,                         /* iteration marks, wave dash, ellipses */
        0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087, 0x308E, 0x3095, 0x3096, /* small hiragana */
        0x30A1, 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30F5, 0x30F6, /* small katakana */
        ',', '.', ':', ';', '!', '?', ')', ']', '}', '%',
        0
    };
    static const uint32_t no_end[] = {
        0xFF08, 0x300C, 0x300E, 0x3010, 0x3014, 0x3008, 0x300A, 0x3018, 0x3016, 0xFF5B, 0xFF3B, /* opening brackets and quotes */
        '(', '[', '{',
        0
    };
    uint32_t i;
    for(i = 0; no_start[i] != 0; i++) if(b == no_start[i]) return true;
    for(i = 0; no_end[i] != 0; i++) if(a == no_end[i]) return true;
    return false;
}

]=])

string(SUBSTRING "${_text}" 0 ${_at_fn} _head)
string(SUBSTRING "${_text}" ${_at_fn} -1 _tail)
string(REPLACE "${_anchor_if}"
  "else if((lv_text_is_a_word(letter_next) || lv_text_is_a_word(letter)) && !hml_no_break_between(letter, letter_next)) {"
  _tail "${_tail}")
file(WRITE "${_file}" "${_head}${_fn}${_tail}")
message(STATUS "lvgl_kinsoku.cmake: Japanese / Chinese line breaking added to ${_file}")
