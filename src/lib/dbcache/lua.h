#pragma once

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

void       lua_exec_callback(lua_State *L, int callback_ref, const char *data);
lua_State *lua_load_script(const char *file);
