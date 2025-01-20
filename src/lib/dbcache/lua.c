#include <dbcache/lua.h>

void lua_exec_callback(lua_State *L, int callback_ref, const char *data)
{
    if (callback_ref == LUA_NOREF) {
        printf("Callback no definido o inválido.\n");
        return;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, callback_ref);
    lua_pushstring(L, data);

    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        fprintf(stderr, "Error ejecutando callback: %s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
    }
}
