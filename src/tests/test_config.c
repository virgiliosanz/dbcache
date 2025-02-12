#undef NDBUG
#include <core/minunit.h>
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <stdint.h>

static char *exec_lua_func(lua_State *L, sds func_name, const char *data)
{
    int s = 0;
    lua_getglobal(L, func_name);
    mu_assert(
        lua_isfunction(L, -1), "'%s' is not a valid lua function", func_name);

    lua_pushstring(L, data);
    s = lua_pcall(L, 1, 0, 0);
    if (s != LUA_OK) {
    }
    mu_assert(s == LUA_OK,
              "Error calling Lua function %s: %s\n",
              func_name,
              lua_tostring(L, -1));

    return 0;
}

static char *check_config(const char *lua_file)
{
    lua_State *L = lua_load_script(lua_file);
    mu_assert(L, "Error reading lua_file: '%s'", lua_file);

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

    char *ret = 0;
#define test_callback(cb, name)                                                \
    ret = exec_lua_func(                                                       \
        cfg->lua, cfg->callbacks.cb.func_name, name ": ejemplo de datos");     \
    mu_assert(!ret, "error running callback '%s': %s", name, ret);

    test_callback(on_select, "on_select");
    test_callback(on_insert, "on_insert");
    test_callback(on_update, "on_update");
    test_callback(on_delete, "on_delete");
    test_callback(on_create, "on_create");
    test_callback(on_alter, "on_alter");
    test_callback(on_drop, "on_drop");
    test_callback(on_procedure, "on_procedure");

    /* lua_close(L); */
    conf_free();

    return 0;
}

char *test_db2(void) { return check_config("etc/db2.lua"); }
char *test_oracle(void) { return check_config("etc/oracle.lua"); }
char *test_mssql(void) { return check_config("etc/mssql.lua"); }
char *test_pgsql(void) { return check_config("etc/pgsql.lua"); }
char *test_mysql(void) { return check_config("etc/mysql.lua"); }
char *test_debug(void) { return check_config("etc/debug.lua"); }

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_db2);
    mu_run_test(test_debug);
    mu_run_test(test_oracle);
    mu_run_test(test_mssql);
    mu_run_test(test_pgsql);
    mu_run_test(test_mysql);

    mu_run_test(test_realod_scripts);

    return NULL;
}

RUN_TESTS(all_tests)
