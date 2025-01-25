#undef NDBUG
#include <core/minunit.h>
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <stdint.h>

const char *lua_file = "etc/init.lua";

char *test_config(void)
{
    lua_State *L = luaL_newstate();
    luaL_openlibs(L);

    int res = luaL_dofile(L, lua_file);
    mu_assert(res == LUA_OK, "Error reading lua_file: '%s'", lua_file);

    bool r = conf_read_lua(L);
    mu_assert(r, "Error reding conf");
    const config_t     *conf = theConfig();
    const conf_entry_t *entry;

    for (int i = 0; i < conf->n; i++) {
        entry = &conf->entries[i];

        log_info("[%s] Redis:", entry->key);
        log_info("[%s]   Host: %s", entry->key, entry->redis.host);
        log_info("[%s]   UserName: %s", entry->key, entry->redis.username);
        log_info("[%s]   Password: %s", entry->key, entry->redis.password);
        log_info("[%s]   port: %d", entry->key, entry->redis.port);
        log_info("[%s]   timeout: %d", entry->key, entry->redis.timeout);
        log_info("[%s] Proxy:", entry->key);
        log_info("[%s]   Local Addr: %s", entry->key, entry->proxy.listen_addr);
        log_info("[%s]   Local Port: %d", entry->key, entry->proxy.listen_port);
        log_info(
            "[%s]   Remote Addr: %s", entry->key, entry->proxy.remote_host);
        log_info(
            "[%s]   Remote Port: %d", entry->key, entry->proxy.remote_port);
        log_info("[%s]   Db Name: %s", entry->key, entry->proxy.db_name);
        log_info("[%s]   Db Version: %s", entry->key, entry->proxy.db_version);
        log_info("[%s] Cache:", entry->key);
        log_info("[%s]   Prefix: %s", entry->key, entry->cache.key_prefix);
        log_info(
            "[%s]   Default TTL: %zu", entry->key, entry->cache.default_ttl);

        /* if (0 == configs[i].redis.username[0]) { */
        /*     printf("username is empty\n"); */
        /* } */
        /**/
        // Ejecutar un callback como ejemplo
        log_info("Ejecutando callback 'on_select':");
        lua_exec_callback(L, entry->callbacks.on_select, "Ejemplo de datos");
    }

    lua_close(L);
    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_config);

    return NULL;
}

RUN_TESTS(all_tests)
