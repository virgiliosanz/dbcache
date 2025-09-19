// #define DEBUG_HERE

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <lauxlib.h>

#include "config.h"
#include "dbg.h"
#include "lua.h"
#include "memory.h"

static char *CB_NAMES[] = { "on_unknown", "on_select", "on_insert",
                            "on_update",  "on_delete", "on_create",
                            "on_alter",   "on_drop",   "on_procedure" };

// Helper functions
static config_s  *_conf_read_lua(lua_State *L);
static void       _read_redis_config(lua_State *L, conf_redis_s *redis);
static void       _read_proxy_config(lua_State *L, conf_proxy_s *proxy);
static void       _read_web_config(lua_State *L, conf_web_s *web);
static void       _read_callbacks_config(lua_State *L, conf_callback_s cb[]);
static lua_State *_conf_load_lua(const char *file);

/******************************************
 * IMPLEMENTATION FUNCTIONS
 ******************************************/
config_s *conf_load(const char *file)
{
        lua_State *L = _conf_load_lua(file);
        error_if(L == NULL, error, DBC_ERR_NULL_PTR);

        config_s *cfg = _conf_read_lua(L);
        error_if(cfg == NULL, error, "error reading config from lua");

        lua_close(L);

        return cfg;
error:
        return NULL;
}

void conf_free(config_s *cfg)
{
        if (!cfg) return;

        ALLOC_FREE(cfg->redis.host);
        ALLOC_FREE(cfg->redis.username);
        ALLOC_FREE(cfg->redis.password);
        ALLOC_FREE(cfg->redis.key_prefix);

        ALLOC_FREE(cfg->proxy.listen_addr);
        ALLOC_FREE(cfg->proxy.remote_host);
        ALLOC_FREE(cfg->proxy.db_name);
        ALLOC_FREE(cfg->proxy.db_version);

        ALLOC_FREE(cfg->web.listen_addr);
        ALLOC_FREE(cfg->web.docroot);
        ALLOC_FREE(cfg->web.lua_index);

        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                ALLOC_FREE(cfg->callbacks[i].lua_file);
                /* ALLOC_FREE(cfg->callbacks[i].func_name); */
        }

        ALLOC_FREE(cfg);
}

void config_to_log(config_s *cfg)
{
        if (!cfg) return;

        info("Redis:");
        info("  Host: %s", cfg->redis.host);
        info("  Username: %s", cfg->redis.username);
        info("  Password: %s", cfg->redis.password);
        info("  port: %d", cfg->redis.port);
        info("  Prefix: %s", cfg->redis.key_prefix);
        info("  Connect timeout: %d", cfg->redis.connect_timeout);
        info("  Net readwrite timeout: %d", cfg->redis.net_readwrite_timeout);
        info("  Num redis sockets: %d", cfg->redis.num_redis_socks);
        info("  Connect failure retry delay: %d",
             cfg->redis.connect_failure_retry_delay);
        info("Proxy:");
        info("  Local Addr: %s", cfg->proxy.listen_addr);
        info("  Local Port: %d", cfg->proxy.listen_port);
        info("  Remote Addr: %s", cfg->proxy.remote_host);
        info("  Remote Port: %d", cfg->proxy.remote_port);
        info("  Db Name: %s", cfg->proxy.db_name);
        info("  Db Version: %s", cfg->proxy.db_version);
        info("LUA Callbacks:");
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                info("  file: %s function: %s", cfg->callbacks[i].lua_file,
                     cfg->callbacks[i].func_name);
        }
        info("Web:");
        info("  Listen Addr: %s", cfg->web.listen_addr);
        info("  Port: %d", cfg->web.port);
        info("  Doc Root: %s", cfg->web.docroot);
        info("  LUA Entry Script: %s func: index", cfg->web.lua_index);
}

/******************************************
 * HELPER FUNCTIONS
 ******************************************/
/**
 * Reads lua config and fills the config_s structure into the global var
 */
static config_s *_conf_read_lua(lua_State *L)
{
        error_if(L == NULL, error, DBC_ERR_NULL_PTR);

        config_s *cfg = ALLOC_INIT(config_s, { .lua = L });
        error_if(cfg == NULL, error, DBC_ERR_NOMEM);

        lua_getglobal(L, "Config");
        error_if(!lua_istable(L, -1), error, "Invalid LUA conf");
        lua_pushnil(L);
        lua_pop(L, 1);

        lua_getfield(L, -1, "redis");
        if (lua_istable(L, -1)) {
                _read_redis_config(L, &cfg->redis);
        } else {
                warn("Entry '%s' is not a lua struct/table", "redis");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "proxy");
        if (lua_istable(L, -1)) {
                _read_proxy_config(L, &cfg->proxy);
        } else {
                warn("Entry '%s' is not a lua struct/table", "proxy");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "callbacks");
        if (lua_istable(L, -1)) {
                _read_callbacks_config(L, cfg->callbacks);
        } else {
                warn("Entry '%s' is not a lua struct/table", "callbacks");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "web");
        if (lua_istable(L, -1)) {
                _read_web_config(L, &cfg->web);
        } else {
                warn("Entry '%s' is not a lua struct/table", "web");
        }
        lua_pop(L, 1);

        lua_pop(L, 1);

        info("lua - read configuration complete");

        config_to_log(cfg);

        return cfg;

error:
        lua_pop(L, 1);
        return NULL;
}
/* helpers to get data from lua */
#define GET_STRING(field, name)                                     \
        lua_getfield(L, -1, name);                                  \
        if (lua_isstring(L, -1)) {                                  \
                field = calloc(strlen(luaL_checkstring(L, -1)) + 1, \
                               sizeof(char));                       \
                if (!field) {                                       \
                        error("No memory for storing " #field);     \
                        field = 0;                                  \
                } else {                                            \
                        strcpy(field, luaL_checkstring(L, -1));     \
                }                                                   \
        }                                                           \
        lua_pop(L, 1);

#define GET_INT(field, name)              \
        lua_getfield(L, -1, name);        \
        field = luaL_checkinteger(L, -1); \
        lua_pop(L, 1);

static void _read_redis_config(lua_State *L, conf_redis_s *redis)
{
        GET_STRING(redis->host, "host");
        GET_INT(redis->port, "port");
        GET_STRING(redis->username, "username");
        GET_STRING(redis->password, "password");
        GET_INT(redis->connect_timeout, "connect_timeout");
        GET_INT(redis->net_readwrite_timeout, "net_readwrite_timeout");
        GET_INT(redis->num_redis_socks, "num_redis_socks");
        GET_INT(redis->connect_failure_retry_delay,
                "connect_failure_retry_delay");
        GET_STRING(redis->key_prefix, "key_prefix");
}

// Función para leer la configuración de "proxy"
static void _read_proxy_config(lua_State *L, conf_proxy_s *proxy)
{
        GET_STRING(proxy->listen_addr, "listen_addr");
        GET_INT(proxy->listen_port, "listen_port");
        GET_STRING(proxy->remote_host, "remote_host");
        GET_INT(proxy->remote_port, "remote_port");
        GET_STRING(proxy->db_name, "db_name");
        GET_STRING(proxy->db_version, "db_version");

        if (strcasecmp("oracle", proxy->db_version) == 0) {
                proxy->db = CDB_ORACLE;

        } else if (strcasecmp("db2", proxy->db_version) == 0) {
                proxy->db = CDB_DB2;

        } else if (strcasecmp("mssql", proxy->db_version) == 0) {
                proxy->db = CDB_MMSQL;

        } else if (strcasecmp("mysql", proxy->db_version) == 0) {
                proxy->db = CDB_MYSQL;

        } else if (strcasecmp("pgsql", proxy->db_version) == 0) {
                proxy->db = CDB_PGSQL;

        } else {
                proxy->db = CDB_DEBUG;
        }
}

static void _read_web_config(lua_State *L, conf_web_s *web)
{
        GET_INT(web->port, "port");
        GET_STRING(web->listen_addr, "listen_addr");
        GET_STRING(web->docroot, "docroot");
        GET_STRING(web->lua_index, "lua_index");
}

// Función para leer las referencias de "callbacks"
static void _read_callbacks_config(lua_State *L, conf_callback_s cb[])
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                GET_STRING(cb[i].lua_file, CB_NAMES[i]);
                cb[i].func_name     = CB_NAMES[i];
                cb[i].last_modified = 0;
        }
}

#undef GET_STRING
#undef GET_INT

static lua_State *_conf_load_lua(const char *file)
{
        lua_State *L = luaL_newstate();
        error_if(L == NULL, error, "Cannot create lua state!!!");

        luaL_openlibs(L);

        debug("parsing lua %s", file);
        int res = luaL_dofile(L, file);
        error_if(res != LUA_OK, error, "Error reading lua_file '%s' : %s", file,
                 lua_tostring(L, -1));

        return L;

error:
        lua_pop(L, 1);
        return NULL;
}
