#undef NDBUG
#include "config_tests.h"
#include <core/minunit.h>
#include <core/sds.h>
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <dbcache/query.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <utime.h>

static void push_query_info(lua_State *L, const query_info_t *qi)
{
    lua_newtable(L);

    lua_pushinteger(L, qi->type);
    lua_setfield(L, -2, "type");

    lua_pushstring(L, qi->query);
    lua_setfield(L, -2, "query");

    lua_pushstring(L, qi->normalized);
    lua_setfield(L, -2, "normalized");

    lua_pushstring(L, qi->key);
    lua_setfield(L, -2, "key");

    lua_pushstring(L, qi->fingerprint);
    lua_setfield(L, -2, "fingerprint");

    lua_newtable(L);
    for (size_t i = 0; i < sds_array_len(qi->tables); ++i) {
        lua_pushstring(L, sds_array_get(qi->tables, i));
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "tables");
}

char *test_calbacks(void)
{
    query_info_t   *qi;
    test_queries_t *test_query = test_queries;
    int             s          = 0;

    config_t *cfg = theConfig();
    mu_assert(cfg, "Config is empty");

    lua_State *L = cfg->lua;

    qi = query_info_alloc();
    mu_assert(qi, "Cannot allocate Query Info");

#define test_callback(cb, name)                                                \
    debug("calling %s: %s", cfg->callbacks.cb.func_name, name);                \
    lua_getglobal(L, cfg->callbacks.cb.func_name);                             \
    mu_assert(lua_isfunction(L, -1),                                           \
              "'%s' is not a valid lua function",                              \
              cfg->callbacks.cb.func_name);                                    \
    push_query_info(L, qi);                                                    \
    lua_pushlightuserdata(L, L);                                               \
                                                                               \
    s = lua_pcall(L, 2, 0, 0);                                                 \
    mu_assert(s == LUA_OK,                                                     \
              "Error calling Lua function %s: %s\n",                           \
              cfg->callbacks.cb.func_name,                                     \
              lua_tostring(L, -1));

    while (test_query->query != 0) {
        query_parse(qi, test_query->query);
        switch (qi->type) {
        case QT_UNKNOWN:
            debug("Unkown select type: %s", test_query->query);
            break;
        case QT_SELECT:
            test_callback(on_select, "on_select");
            break;
        case QT_INSERT:
            test_callback(on_insert, "on_insert");
            break;
        case QT_UPDATE:
            test_callback(on_update, "on_update");
            break;
        case QT_DELETE:
            test_callback(on_delete, "on_delete");
            break;
        case QT_CREATE:
            test_callback(on_create, "on_create");
            break;
        case QT_ALTER:
            test_callback(on_alter, "on_alter");
            break;
        case QT_DROP:
            test_callback(on_drop, "on_drop");
            break;
        case QT_PROCEDURE:
            test_callback(on_procedure, "on_procedure");
            break;
        }

        test_query++;
    }

    return 0;
}

static char *check_config(const char *lua_file)
{
    lua_State *L = lua_load_script(lua_file);
    mu_assert(L, "Error reading lua_file: '%s'", lua_file);

    bool r = conf_read_lua(L);
    mu_assert(r, "Error reding conf");
    config_t *cfg = theConfig();

    debug("Redis:");
    debug("  Host: %s", cfg->redis.host);
    debug("  UserName: %s", cfg->redis.username);
    debug("  Password: %s", cfg->redis.password);
    debug("  port: %d", cfg->redis.port);
    debug("  timeout: %d", cfg->redis.timeout);
    debug("Proxy:");
    debug("  Local Addr: %s", cfg->proxy.listen_addr);
    debug("  Local Port: %d", cfg->proxy.listen_port);
    debug("  Remote Addr: %s", cfg->proxy.remote_host);
    debug("  Remote Port: %d", cfg->proxy.remote_port);
    debug("  Db Name: %s", cfg->proxy.db_name);
    debug("  Db Version: %s", cfg->proxy.db_version);
    debug("Cache:");
    debug("  Prefix: %s", cfg->cache.key_prefix);
    debug("  Default TTL: %zu", cfg->cache.default_ttl);
    debug("Debug:");
    debug("  level: %d", cfg->debug.level);
    debug("  logs_path: %s", cfg->debug.logs_path);

    /* if (0 == cfg->redis.username[0]) { */
    /*     printf("username is empty\n"); */
    /* } */

    conf_free();

    return 0;
}

char *test_db2(void) { return check_config("etc/db2.lua"); }
char *test_oracle(void) { return check_config("etc/oracle.lua"); }
char *test_mssql(void) { return check_config("etc/mssql.lua"); }
char *test_pgsql(void) { return check_config("etc/pgsql.lua"); }
char *test_mysql(void) { return check_config("etc/mysql.lua"); }
char *test_debug(void) { return check_config("etc/debug.lua"); }

void change_mtime(const char *filename)
{
    struct stat    foo;
    struct utimbuf new_times;
    int            r = 0;

    r = stat(filename, &foo);
    check(r >= 0, "Error stating: %s", filename);

    new_times.actime  = foo.st_atime; /* keep atime unchanged */
    new_times.modtime = time(NULL);   /* set mtime to current time */

    r = utime(filename, &new_times);
    check(r >= 0, "Error calling utime: %s", filename);

    return;

error:
    return;
}

char *test_reload_scripts(void)
{
    char *ret = 0;

    const char *lua_file = "etc/debug.lua";
    lua_State  *L        = lua_load_script(lua_file);
    mu_assert(L, "Error reading lua_file: '%s'", lua_file);

    bool r = conf_read_lua(L);
    mu_assert(r, "Error reding conf");

    debug("Run callbacks before any change");
    ret = test_calbacks();
    mu_assert(!ret, "%s", ret);

    debug("Run callbacks after reload");
    change_mtime("etc/on_insert.lua");
    change_mtime("etc/on_update.lua");
    conf_reload_callbacks();
    ret = test_calbacks();
    mu_assert(!ret, "%s", ret);

    conf_free();
    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_debug);
    mu_run_test(test_db2);
    mu_run_test(test_oracle);
    mu_run_test(test_mssql);
    mu_run_test(test_pgsql);
    mu_run_test(test_mysql);

    /* mu_run_test(test_calbacks); */
    mu_run_test(test_reload_scripts);

    return NULL;
}

RUN_TESTS(all_tests)
