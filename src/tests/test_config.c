#undef NDBUG
#include <core/minunit.h>
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <stdint.h>

char *check_config(const char *lua_file)
{
    log_info("Testing '%s'", lua_file);
    lua_State *L = luaL_newstate();
    luaL_openlibs(L);

    int res = luaL_dofile(L, lua_file);
    mu_assert(res == LUA_OK, "Error reading lua_file: '%s'", lua_file);

    bool r = conf_read_lua(L);
    mu_assert(r, "Error reding conf");
    config_t *cfg = theConfig();

    log_info("Redis:");
    log_info("  Host: %s", cfg->redis.host);
    log_info("  UserName: %s", cfg->redis.username);
    log_info("  Password: %s", cfg->redis.password);
    log_info("  port: %d", cfg->redis.port);
    log_info("  timeout: %d", cfg->redis.timeout);
    log_info("Proxy:");
    log_info("  Local Addr: %s", cfg->proxy.listen_addr);
    log_info("  Local Port: %d", cfg->proxy.listen_port);
    log_info("  Remote Addr: %s", cfg->proxy.remote_host);
    log_info("  Remote Port: %d", cfg->proxy.remote_port);
    log_info("  Db Name: %s", cfg->proxy.db_name);
    log_info("  Db Version: %s", cfg->proxy.db_version);
    log_info("Cache:");
    log_info("  Prefix: %s", cfg->cache.key_prefix);
    log_info("  Default TTL: %zu", cfg->cache.default_ttl);

    /* if (0 == cfg->redis.username[0]) { */
    /*     printf("username is empty\n"); */
    /* } */

    // Ejecutar un callback como ejemplo
    log_info("Ejecutando callback 'on_select':");
    lua_exec_callback(L, cfg->callbacks.on_select, "Ejemplo de datos");

    lua_close(L);
    conf_free();

    return 0;
}

char *test_db2(void) { return check_config("etc/db2.lua"); }
char *test_oracle(void) { return check_config("etc/oracle.lua"); }
char *test_mssql(void) { return check_config("etc/mssql.lua"); }
char *test_pgsql(void) { return check_config("etc/pgsql.lua"); }
char *test_mysql(void) { return check_config("etc/mysql.lua"); }

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_db2);
    mu_run_test(test_oracle);
    mu_run_test(test_mssql);
    mu_run_test(test_pgsql);
    mu_run_test(test_mysql);

    return NULL;
}

RUN_TESTS(all_tests)
