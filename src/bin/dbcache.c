#include <core/dbg.h>
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <dbcache/proxy.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    char *config_file;
    /* check( */
    /*     argc == 2, "No lua configuration. Usage: %s config_file.lua",
     * argv[0]); */
    if (argc == 2) {
        config_file = argv[1];
    } else {
        config_file = "etc/pgsql.lua";
    }

    info("reading configuration in '%s'", config_file);

    lua_State *L = lua_load_script(config_file);
    error_if(L == NULL, error, "parsing Lua file: %s", config_file);

    bool r = conf_read_lua(L);
    error_if(r == false, error, "parsing lua file: %s", config_file);

    // register exported c functions
    lua_register_functions(L);

    config_t *cfg = theConfig();
    error_if(cfg == NULL, error, "Cannot get configuration");

    info("opening proxy for dabase '%s' version '%s'",
         cfg->proxy.db_name,
         cfg->proxy.db_version);
    info("proxy definition %s:%d <> %s:%d",
         cfg->proxy.listen_addr,
         cfg->proxy.listen_port,
         cfg->proxy.remote_host,
         cfg->proxy.remote_port);

    info("redis: %s:%d (user: '%s' / pass: '%s') Timout: %dms",
         cfg->redis.host,
         cfg->redis.port,
         cfg->redis.username ? "(empty)" : cfg->redis.username,
         cfg->redis.password ? "(empty)" : "xxxxxxx",
         cfg->redis.timeout);

    proxy_serve();

    conf_free();

    return EXIT_SUCCESS;

error:
    return EXIT_FAILURE;
}
