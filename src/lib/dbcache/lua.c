#include <lauxlib.h>

#include <core/dbg.h>
#include <core/macros.h>

#include <dbcache/cache.h>
#include <dbcache/lua.h>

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

static int l_store_query(lua_State *L)
{
    cache_t *cache = lua_touserdata(L, 1);
    error_if(cache == NULL, error, "Cache data empty from lua");

    size_t ttl = luaL_checkinteger(L, 2);

    cache_store_query(cache, ttl);

    return 0;

error:
    return luaL_error(L, "error getting cache data");
}

void lua_register_functions(lua_State *L)
{
    lua_register(L, "dbcache_store_query", l_store_query);

    return;
}
