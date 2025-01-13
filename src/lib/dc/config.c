#include <core/dbg.h>
#include <dc/config.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdlib.h>
#include <unistd.h>

static dc_config_t g_cfg;

#define dc_debug_config(cfg)                                                   \
    debug("redis section");                                                    \
    debug("\thost = %s", cfg.redis.host);                                      \
    debug("\tport = %d", cfg.redis.port);                                      \
    debug("\tusername = %s", cfg.redis.username);                              \
    debug("\tpassword = %s", cfg.redis.password);                              \
    debug("\ttimeout = %d", cfg.redis.timeout);                                \
                                                                               \
    debug("proxy section");                                                    \
    debug("\tlisten_addr = %s", cfg.proxy.listen_addr);                        \
    debug("\tlisten_port = %d", cfg.proxy.listen_port);                        \
    debug("\tremote_host = %s", cfg.proxy.remote_host);                        \
    debug("\tremote_port = %d", cfg.proxy.remote_port);                        \
    debug("\tread_timeout = %d", cfg.proxy.read_timeout);                      \
    debug("\twrite_timeout = %d", cfg.proxy.write_timeout);                    \
    debug("\tdb_name = %s", cfg.proxy.db_name);                                \
    debug("\tdb_version = %s", cfg.proxy.db_version);

const dc_config_t *dc_conf(void) { return &g_cfg; }

const char *dc_cfg_find_config_file(int argc, char *argv[])
{
    int opt;
    while ((opt = getopt(argc, argv, "i:")) != -1) {
        switch (opt) {
        case 'i':
            return optarg;
        }
    }

    char *conf_file;
    conf_file = getenv(DC_CONF_ENV_INIT_LUA);
    if (conf_file != NULL) return conf_file;

    return DC_CONF_DEFAULT_INIT_LUA;
}

#define LUA_GETSTRING(L, key, val)                                             \
    lua_getfield(L, -1, key);                                                  \
    val = lua_tostring(L, -1) ? strdup(lua_tostring(L, -1)) : NULL;            \
    lua_pop(L, 1)

#define LUA_GETINTEGER(L, key, val)                                            \
    lua_getfield(L, -1, key);                                                  \
    val = lua_tointeger(L, -1);                                                \
    lua_pop(L, 1)

const dc_config_t *dc_config_load(const char *configFile)
{
    lua_State *L;
    int        r;

    debug("Loading lua config: %s", configFile);
    L = luaL_newstate();
    luaL_openlibs(L);
    r = luaL_loadfile(L, configFile);
    check(r == LUA_OK, "Error loading file: %s", lua_tostring(L, -1));

    r = lua_pcall(L, 0, 0, 0);
    check(r == LUA_OK, "Error loading file: %s", lua_tostring(L, -1));

    check(L, "Cannot load lua...");

    debug("Loading redis section");
    lua_getglobal(L, "config");

    lua_getfield(L, -1, "redis");
    LUA_GETSTRING(L, "host", g_cfg.redis.host);
    LUA_GETINTEGER(L, "port", g_cfg.redis.port);
    LUA_GETSTRING(L, "username", g_cfg.redis.username);
    LUA_GETSTRING(L, "password", g_cfg.redis.password);
    LUA_GETINTEGER(L, "timeout", g_cfg.redis.timeout);
    lua_pop(L, 1); // pop redis table

    debug("Loading proxy section");
    lua_getfield(L, -1, "proxy");
    LUA_GETSTRING(L, "listen_addr", g_cfg.proxy.listen_addr);
    LUA_GETINTEGER(L, "listen_port", g_cfg.proxy.listen_port);
    LUA_GETSTRING(L, "remote_host", g_cfg.proxy.remote_host);
    LUA_GETINTEGER(L, "remote_port", g_cfg.proxy.remote_port);
    LUA_GETINTEGER(L, "read_timeout", g_cfg.proxy.read_timeout);
    LUA_GETINTEGER(L, "write_timeout", g_cfg.proxy.write_timeout);
    LUA_GETSTRING(L, "db_name", g_cfg.proxy.db_name);
    LUA_GETSTRING(L, "db_version", g_cfg.proxy.db_version);
    lua_pop(L, 1); // pop proxy table
                   //
    debug("closing lua script %s", configFile);
    dc_debug_config(g_cfg);

    lua_close(L);
    return &g_cfg;

error:
    if (L) lua_close(L);
    return 0;
}
