#pragma once

#include <lualib.h>

#include <core/sds.h>

#include <dbcache/cache.h>
#include <dbcache/query.h>

lua_State *lua_load_script(const char *file);

void lua_exec_callback(cache_t            *cache,
                       const query_info_t *qi,
                       const sds_array_t  *streams);

// Exported C functions to LUA...
void lua_register_functions(lua_State *L);
