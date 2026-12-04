#include "lua_guard.hpp"

void (*hml_lua_step)(lua_State* L, size_t weight) = nullptr;

void hml_lua_match_step(lua_State* L, size_t subject_len)
{
    if(hml_lua_step) hml_lua_step(L, subject_len);
}

int hml_lua_geti(lua_State* L, int idx, lua_Integer n)
{
    if(hml_lua_step) hml_lua_step(L, 0);
    return lua_geti(L, idx, n);
}

void hml_lua_seti(lua_State* L, int idx, lua_Integer n)
{
    if(hml_lua_step) hml_lua_step(L, 0);
    lua_seti(L, idx, n);
}
