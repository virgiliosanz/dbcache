#include <core/dbg.h>
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <dbcache/proxy.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    check(argc == 2,
          "No lua configuration. Usage: %s config_lua_file.lua",
          argv[0]);

    lua_State *L = luaL_newstate();
    luaL_openlibs(L);

    log_info("parsing lua %s", argv[1]);

    int res = luaL_dofile(L, argv[1]);
    check(res == LUA_OK, "Error reading lua_file: '%s'", argv[1]);

    bool r = conf_read_lua(L);
    check(r, "Error parsing lua file: %s", argv[1]);

    proxy_run(L, theConfig());

    return EXIT_SUCCESS;

error:
    return EXIT_FAILURE;
}
