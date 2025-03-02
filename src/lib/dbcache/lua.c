#include <string.h>

#include <lauxlib.h>

#include <core/dbg.h>
#include <core/macros.h>

#include <dbcache/cache.h>
#include <dbcache/lua.h>
#include <dbcache/query.h>

static void push_query_info(lua_State *L, const query_info_t *qi);

lua_State *lua_load_script(const char *file)
{
        lua_State *L = luaL_newstate();
        error_if(L == NULL, error, "Cannot create lua state!!!");

        luaL_openlibs(L);

        trace("parsing lua %s", file);
        int res = luaL_dofile(L, file);
        error_if(res != LUA_OK, error, "Error reading lua_file: '%s'", file);

        return L;

error:
        return NULL;
}

typedef struct lua_cache_data {
        cache_t           *cache;
        const sds_array_t *streams;
        query_info_t      *qi;
} lua_cache_data_t;
//
// We make copies of everything and store them on lua_cache_data_t to avoid race
// conditions. LUA scripts run in its own threat...
//
void lua_exec_callback(cache_t            *cache,
                       const query_info_t *qi,
                       const sds_array_t  *streams)
{
        sds_array_t  *streams_copy = 0;
        query_info_t *qi_copy      = 0;

        error_if(cache == NULL, error, "cache data is empty");

        // TODO Export has_internal_tables in cache...
        if (cache_has_internal_tables(cache, qi)) {
                trace("do not run lua on internal database tables: %s",
                      qi->query);
                return;
        }

        const conf_callback_t *cb = cache->lua_cbs[qi->type];
        trace("Calling lua for: %s - (%s - %s)",
              cb->func_name,
              qi->fingerprint,
              qi->key);

        trace("SQL from lua:\n%s", qi->query);

        lua_getglobal(cache->lua, cb->func_name);
        error_if(lua_isfunction(cache->lua, -1) == 0,
                 error,
                 "'%s' is not a valid lua function",
                 cb->func_name);
        push_query_info(cache->lua, qi);

        streams_copy = sds_array_copy(streams);
        error_if(streams_copy == NULL, error, "not enough memory");

        qi_copy = query_info_copy(qi);
        error_if(qi_copy == NULL, error, "not enough memory");

        lua_cache_data_t lcd = {
            .cache = cache, .streams = streams_copy, .qi = qi_copy};
        lua_pushlightuserdata(cache->lua, &lcd);

        int s = lua_pcall(cache->lua, 2, 0, 0);
        debug("After lua call....");
        error_if(s != LUA_OK,
                 error,
                 "Error calling Lua function %s: %s\n",
                 cb->func_name,
                 lua_tostring(cache->lua, -1));

        sds_array_free(streams_copy);
        query_info_free(qi_copy);

        return;

error:
        if (streams_copy) sds_array_free(streams_copy);
        if (qi_copy) query_info_free(qi_copy);
        lua_pop(cache->lua, 1);
        return;
}

// ===========================================================================
// Exported fiunctions
// ===========================================================================
static int l_store_query(lua_State *L)
{
        lua_cache_data_t *lcd = lua_touserdata(L, 1);
        error_if(lcd == NULL, error, "Cache data empty from lua");

        size_t ttl = luaL_checkinteger(L, 2);

        cache_store_query(lcd->cache, lcd->qi, lcd->streams, ttl);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_for_table(lua_State *L)
{
        lua_cache_data_t *lcd = lua_touserdata(L, 1);
        error_if(lcd == NULL, error, "Cache data empty from lua");

        error_if(!luaL_checkstring(L, 2), error, "table name is not comming");
        const char *table = luaL_checkstring(L, 2);

        cache_clean_for_table(lcd->cache, lcd->qi, table);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_for_type(lua_State *L)
{
        lua_cache_data_t *lcd = lua_touserdata(L, 1);
        error_if(lcd == NULL, error, "Cache data empty from lua");

        cache_clean_for_fingerprint(lcd->cache, lcd->qi->fingerprint);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_query(lua_State *L)
{
        lua_cache_data_t *lcd = lua_touserdata(L, 1);
        error_if(lcd == NULL, error, "Cache data empty from lua");

        cache_clean_query(lcd->cache, lcd->qi);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_log(lua_State *L)
{
        fprintf(stderr, "[LUA] %s - %s\n", dbg_time(), luaL_checkstring(L, 1));
        return 0;
}

void lua_register_functions(lua_State *L)
{
        lua_register(L, "dbcache_store_query", l_store_query);
        lua_register(L, "dbcache_clean_queries_in_table", l_clean_for_table);
        lua_register(L, "dbcache_clean_queries_of_type", l_clean_for_type);
        lua_register(L, "dbcache_clean_query", l_clean_query);
        lua_register(L, "dbcache_log", l_log);

        return;
}

// ===========================================================================
// Helper functions
// ===========================================================================
static void push_query_info(lua_State *L, const query_info_t *qi)
{
        lua_newtable(L);

        lua_pushinteger(L, qi->type);
        lua_setfield(L, -2, "type");

        lua_pushstring(L, qi->query);
        lua_setfield(L, -2, "query");

        lua_pushstring(L, qi->normalized);
        lua_setfield(L, -2, "normalized");

        lua_pushstring(L, qi->key);
        lua_setfield(L, -2, "key");

        lua_pushstring(L, qi->fingerprint);
        lua_setfield(L, -2, "fingerprint");

        lua_newtable(L);
        for (size_t i = 0; i < sds_array_len(qi->tables); ++i) {
                lua_pushstring(L, sds_array_get(qi->tables, i));
                lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "tables");
}
