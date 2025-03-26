#include <string.h>

#include <lauxlib.h>

#include <core/dbg.h>
#include <core/macros.h>

#include <dbcache/cache.h>
#include <dbcache/db/common.h>
#include <dbcache/lua.h>
#include <dbcache/observability.h>
#include <dbcache/query.h>

static void push_query_info(lua_State *L, const query_info_s *qi);

lua_State *lua_load_script(const char *file)
{
        lua_State *L = luaL_newstate();
        error_if(L == NULL, error, "Cannot create lua state!!!");

        luaL_openlibs(L);

        debug("parsing lua %s", file);
        int res = luaL_dofile(L, file);
        error_if(res != LUA_OK,
                 error,
                 "Error reading lua_file '%s' : %s",
                 file,
                 lua_tostring(L, -1));

        return L;

error:
        lua_pop(L, 1);
        return NULL;
}

typedef struct lua_cache_data {
        cache_s         *cache;
        observability_s *observ;
        sds_array_s     *streams;
        query_info_s    *qi;
        double           duration;
} lua_cache_data_s;
//
// We make copies of everything and store them on lua_cache_data_t to avoid race
// conditions. LUA scripts run in its own threat...
//
void lua_exec_callback(db_protocol_s *dbp)
{
        query_info_s *qi_copy      = 0;
        sds_array_s  *streams_copy = 0;

        error_if(dbp == NULL, error, "protocol data is empty");
        error_if(dbp->cache == NULL, error, "cache info is empty");

        // Check the callback to call
        const conf_callback_s *cb = dbp->cache->lua_cbs[dbp->session.qi->type];
        debug("Calling lua for: %s - (%s - %s)",
              cb->func_name,
              dbp->session.qi->fingerprint,
              dbp->session.qi->key);

        debug("SQL from lua:\n%s", dbp->session.qi->query);

        lua_getglobal(dbp->cache->lua, cb->func_name);
        error_if(lua_isfunction(dbp->cache->lua, -1) == 0,
                 error,
                 "'%s' is not a valid lua function",
                 cb->func_name);
        push_query_info(dbp->cache->lua, dbp->session.qi);

        // Copy data...
        qi_copy = query_info_copy(dbp->session.qi);
        error_if(qi_copy == NULL, error, "not enough memory");

        streams_copy = sds_array_copy(dbp->session.streams);
        error_if(streams_copy == NULL, error, "not enough memory");

        double           duration = db_protocol_session_duration(dbp);
        lua_cache_data_s cdata    = {.cache    = dbp->cache,
                                     .observ   = dbp->observ,
                                     .streams  = streams_copy,
                                     .qi       = qi_copy,
                                     .duration = duration};

        lua_pushlightuserdata(dbp->cache->lua, &cdata);

        // call lua!
        int s = lua_pcall(dbp->cache->lua, 2, 0, 0);
        debug("After lua call....");
        error_if(s != LUA_OK,
                 error,
                 "Error calling Lua function %s: %s\n",
                 cb->func_name,
                 lua_tostring(dbp->cache->lua, -1));

        query_info_free(qi_copy);
        sds_array_free(streams_copy);

        return;

error:
        query_info_free(qi_copy);
        sds_array_free(streams_copy);
        lua_pop(dbp->cache->lua, 1);
        return;
}

// ===========================================================================
// Exported functions
// ===========================================================================
static int l_store_query(lua_State *L)
{
        lua_cache_data_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, "data empty from lua");

        size_t ttl = luaL_checkinteger(L, 2);

        cache_store_query(
            cdata->cache, cdata->qi, cdata->streams, cdata->duration, ttl);

        observability_cached_query(cdata->observ, cdata->qi);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_for_table(lua_State *L)
{
        lua_cache_data_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, "data empty from lua");

        error_if(!luaL_checkstring(L, 2), error, "table name is not comming");
        const char *table = luaL_checkstring(L, 2);

        cache_clean_for_table(cdata->cache, table);
        observability_cleaned_by(cdata->observ, "table", table);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_for_type(lua_State *L)
{
        lua_cache_data_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, "data empty from lua");

        cache_clean_for_fingerprint(cdata->cache, cdata->qi->fingerprint);
        observability_cleaned_by(
            cdata->observ, "fingerprint", cdata->qi->fingerprint);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_query(lua_State *L)
{
        lua_cache_data_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, "data empty from lua");

        cache_clean_query(cdata->cache, cdata->qi);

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
static void push_query_info(lua_State *L, const query_info_s *qi)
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
