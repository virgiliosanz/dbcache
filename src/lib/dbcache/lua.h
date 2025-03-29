#pragma once

#include <dbcache/cache.h>
#include <dbcache/db.h>
#include <dbcache/observability.h>
#include <lualib.h>

typedef struct lua_session {
        cache_s         *cache;
        observability_s *obs;
        query_s         *qi;
        string_stack_s  *streams;
        double           duration;
} lua_session_s;

lua_State *lua_load_script(const char *file);

// Exported C functions to LUA...
void lua_register_functions(lua_State *L);

void lua_exec_callback(const conf_callback_s *cb, db_s *db);
