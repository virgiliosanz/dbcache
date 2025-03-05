#pragma once

#include <lualib.h>

#include <core/sds.h>

#include <dbcache/db/common.h>

lua_State *lua_load_script(const char *file);

void lua_exec_callback(db_protocol_t *dbp);

// Exported C functions to LUA...
void lua_register_functions(lua_State *L);
