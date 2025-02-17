#include <core/dbg.h>
#include <core/macros.h>
#include <dbcache/lua.h>
#include <dbcache/query.h>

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

void lua_register_functions(lua_State *L)
{
    UNUSED(L);
    return;
}
