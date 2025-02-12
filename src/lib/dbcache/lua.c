#include <core/dbg.h>
#include <dbcache/lua.h>

void lua_exec_callback(lua_State *L, int callback_ref, const char *data)
{
    check(callback_ref != LUA_NOREF, "Not defined or invalid callback");

    lua_rawgeti(L, LUA_REGISTRYINDEX, callback_ref);
    lua_pushstring(L, data);

    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        log_err("Error in callback: %s", lua_tostring(L, -1));
        lua_pop(L, 1);
    }

error:

    return;
}

lua_State *lua_load_script(const char *file)
{
    lua_State *L = luaL_newstate();
    check(L, "Cannot create lua state!!!");

    luaL_openlibs(L);

    debug("parsing lua %s", file);
    int res = luaL_dofile(L, file);
    check(res == LUA_OK, "Error reading lua_file: '%s'", file);

    return L;

error:
    return NULL;
}
