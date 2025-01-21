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

    lua_State *L = lua_load_script(argv[1]);
    check(L != NULL, "Error parsing Lua file: %s", argv[1]);

    bool r = conf_read_lua(L);
    check(r, "Error parsing lua file: %s", argv[1]);

    proxy_run(L, theConfig());

    return EXIT_SUCCESS;

error:
    return EXIT_FAILURE;
}
