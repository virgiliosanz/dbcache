#pragma once

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

lua_State *lua_load_script(const char *file);

// Exported C functions to LUA...
void lua_register_functions(lua_State *L);
