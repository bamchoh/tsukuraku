// The places in Lua's own libraries where a script could keep the processor without running one VM instruction - the
// count hook of the script engine (script.cpp) never fires there, so its timeout did not either (review 4 SEC13):
//
//   string.find / match / gmatch / gsub   a pattern that backtracks ("a-a-a-a-b" on a long text)
//   table.move / insert / remove / concat / sort / unpack   a loop over as many elements as __len says
//
// Each step of those loops calls hml_lua_step (when it is set): the script engine counts them and raises its
// timeout from there. lstrlib.c is compiled with one line added at
// the top of match(), ltablib.c with lua_geti / lua_seti named hml_lua_geti / hml_lua_seti (see CMakeLists.txt).
#pragma once
#include <cstddef>
#include "lua.h"

// weight: how much work one step may stand for (the length of the text a pattern runs over)
extern void (*hml_lua_step)(lua_State* L, size_t weight);

void hml_lua_match_step(lua_State* L, size_t subject_len);
int  hml_lua_geti(lua_State* L, int idx, lua_Integer n);
void hml_lua_seti(lua_State* L, int idx, lua_Integer n);
