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
        config_file = "etc/debug.lua";
    }

    log_info("reading configuration in '%s'", config_file);

    lua_State *L = lua_load_script(config_file);
    check(L != NULL, "Error parsing Lua file: %s", config_file);

    bool r = conf_read_lua(L);
    check(r, "Error parsing lua file: %s", config_file);

    config_t *cfg = theConfig();
    check(cfg, "Cannot get configuration");

    log_info("opening proxy for dabase '%s' version '%s'",
             cfg->proxy.db_name,
             cfg->proxy.db_version);
    log_info("proxy definition %s:%d <> %s:%d",
             cfg->proxy.listen_addr,
             cfg->proxy.listen_port,
             cfg->proxy.remote_host,
             cfg->proxy.remote_port);

    log_info("redis: %s:%d (user: '%s' / pass: '%s') Timout: %dms",
             cfg->redis.host,
             cfg->redis.port,
             cfg->redis.username ? "(empty)" : cfg->redis.username,
             cfg->redis.password ? "(empty)" : "xxxxxxx",
             cfg->redis.timeout);

    log_info("cache: default ttl=%zums key prefix = '%s'",
             cfg->cache.default_ttl,
             cfg->cache.key_prefix);

    proxy_serve();

    conf_free();

    return EXIT_SUCCESS;

error:
    return EXIT_FAILURE;
}
