#include <sys/stat.h>

#include <core/dbg.h>
#include <core/memory.h>

#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <lauxlib.h>

static char *CB_NAMES[] = {"on_unknown",
                           "on_select",
                           "on_insert",
                           "on_update",
                           "on_delete",
                           "on_create",
                           "on_alter",
                           "on_drop",
                           "on_procedure"};

// Helper functions
static config_s *conf_read_lua(lua_State *L);

static void read_redis_config(lua_State *L, conf_redis_s *redis);
static void read_proxy_config(lua_State *L, conf_proxy_s *proxy);
static void read_debug_config(lua_State *L, conf_debug_s *debug);
static void read_web_config(lua_State *L, conf_web_s *web);

static void read_callbacks_config(lua_State *L, conf_callback_s cb[]);
static void free_callbacks(config_s *cfg);

static void load_lua_cb_script(lua_State *L, conf_callback_s *cb);
static void load_lua_scripts(config_s *cfg);

static time_t modified_time_for_file(const char *filename);

static void print_config(config_s *cfg);

config_s *conf_load(const char *file)
{
        lua_State *L = lua_load_script(file);
        error_if(L == NULL, error, "getting lua state");

        config_s *cfg = conf_read_lua(L);
        error_if(cfg == NULL, error, "error reading config from lua");

        // register exported c functions
        lua_register_functions(L);

        dbg_level_set(cfg->debug.verbosity);

        return cfg;
error:
        return NULL;
}

void conf_reload_callbacks(config_s *cfg)
{
        time_t mtime = 0;

        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                if (!cfg->callbacks[i].lua_file) continue;
                if (sdslen(cfg->callbacks[i].lua_file) == 0) continue;

                mtime = modified_time_for_file(cfg->callbacks[i].lua_file);
                if (cfg->callbacks[i].last_modified < mtime) {
                        info("reloading '%s' timestamps differ %ld < %ld",
                             cfg->callbacks[i].lua_file,
                             cfg->callbacks[i].last_modified,
                             mtime);
                        load_lua_cb_script(cfg->lua, &cfg->callbacks[i]);
                }
        }
}

void conf_free(config_s *cfg)
{
        sdsfree(cfg->redis.host);
        sdsfree(cfg->redis.username);
        sdsfree(cfg->redis.password);
        sdsfree(cfg->redis.key_prefix);

        sdsfree(cfg->proxy.listen_addr);
        sdsfree(cfg->proxy.remote_host);
        sdsfree(cfg->proxy.db_name);
        sdsfree(cfg->proxy.db_version);

        // sdsfree(CFG.debug.logs_path);

        sdsfree(cfg->web.docroot);
        sdsfree(cfg->web.lua_entry);

        free_callbacks(cfg);

        ALLOC_FREE(cfg);
}

/******************************************
 * HELPER FUNCTIONS
 ******************************************/
/**
 * Reads lua config and fills the config_s structure into the global var
 */
static config_s *conf_read_lua(lua_State *L)
{
        error_if(L == NULL, error, "lua object is null");

        config_s *cfg = ALLOC_INIT(config_s, {.lua = L});
        error_if(cfg == NULL, error, "not enough memory");

        lua_getglobal(L, "Config");
        error_if(!lua_istable(L, -1), error, "Invalid LUA conf");
        lua_pushnil(L);
        lua_pop(L, 1);

        debug("lua - reading redis config");
        lua_getfield(L, -1, "redis");
        if (lua_istable(L, -1)) {
                read_redis_config(L, &cfg->redis);
        } else {
                warn("Entry '%s' is not a lua struct/table", "redis");
        }
        lua_pop(L, 1);

        debug("lua - reading proxy config");
        lua_getfield(L, -1, "proxy");
        if (lua_istable(L, -1)) {
                read_proxy_config(L, &cfg->proxy);
        } else {
                warn("Entry '%s' is not a lua struct/table", "proxy");
        }
        lua_pop(L, 1);

        debug("lua - reading debug config");
        lua_getfield(L, -1, "debug");
        if (lua_istable(L, -1)) {
                read_debug_config(L, &cfg->debug);
        } else {
                warn("Entry '%s' is not a lua struct/table", "debug");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "callbacks");
        if (lua_istable(L, -1)) {
                read_callbacks_config(L, cfg->callbacks);
        } else {
                warn("Entry '%s' is not a lua struct/table", "callbacks");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "web");
        if (lua_istable(L, -1)) {
                read_web_config(L, &cfg->web);
        } else {
                warn("Entry '%s' is not a lua struct/table", "web");
        }
        lua_pop(L, 1);

        lua_pop(L, 1);

        debug("lua - reading callback scripts");
        load_lua_scripts(cfg);

        info("lua - read configuration complete");

        print_config(cfg);

        return cfg;

error:
        lua_pop(L, 1);
        return NULL;
}
/* helpers to get data from lua */
#define GET_STRING(field, name)                                                \
        lua_getfield(L, -1, name);                                             \
        if (lua_isstring(L, -1)) {                                             \
                field = sdsnew(luaL_checkstring(L, -1));                       \
        }                                                                      \
        lua_pop(L, 1);

#define GET_INT(field, name)                                                   \
        lua_getfield(L, -1, name);                                             \
        field = luaL_checkinteger(L, -1);                                      \
        lua_pop(L, 1);

static void read_redis_config(lua_State *L, conf_redis_s *redis)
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
static void read_proxy_config(lua_State *L, conf_proxy_s *proxy)
{
        GET_STRING(proxy->listen_addr, "listen_addr");
        GET_INT(proxy->listen_port, "listen_port");
        GET_STRING(proxy->remote_host, "remote_host");
        GET_INT(proxy->remote_port, "remote_port");
        GET_STRING(proxy->db_name, "db_name");
        GET_STRING(proxy->db_version, "db_version");
}

static void read_debug_config(lua_State *L, conf_debug_s *debug)
{
        // GET_STRING(debug->logs_path, "logs_path");
        GET_INT(debug->verbosity, "verbosity");
}

static void read_web_config(lua_State *L, conf_web_s *web)
{
        GET_INT(web->port, "port");
        GET_STRING(web->listen_addr, "listen_addr");
        GET_STRING(web->docroot, "docroot");
        GET_STRING(web->lua_entry, "lua_entry");
}

#undef GET_STRING
#undef GET_INT

time_t modified_time_for_file(const char *filename)
{
        struct stat attr;
        if (stat(filename, &attr) == 0) {
                return attr.st_mtime;
        }
        return 0;
}

// Función para leer las referencias de "callbacks"
static void read_callbacks_config(lua_State *L, conf_callback_s cb[])
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                lua_getfield(L, -1, CB_NAMES[i]);
                if (lua_isstring(L, -1)) {
                        cb[i].lua_file = sdsnew(luaL_checkstring(L, -1));
                }
                lua_pop(L, 1);
                cb[i].func_name     = sdsnew(CB_NAMES[i]);
                cb[i].last_modified = 0;
        }
}

static void load_lua_cb_script(lua_State *L, conf_callback_s *cb)
{
        // No callback file to be read....
        if (!cb->lua_file) return;
        if (sdslen(cb->lua_file) == 0) return;

        int s = luaL_dofile(L, cb->lua_file);
        error_if(s != LUA_OK,
                 error,
                 "Error loading '%s': %s\n",
                 cb->lua_file,
                 lua_tostring(L, -1));

        lua_getglobal(L, cb->func_name);
        error_if(!lua_isfunction(L, -1),
                 error,
                 "'%s is not a valid Lua function in '%s'\n",
                 cb->func_name,
                 cb->lua_file);

        cb->last_modified = modified_time_for_file(cb->lua_file);

error:
        lua_pop(L, 1); // Remove function from stack
        return;
}

/**
 * Load or reload the callbacks scripts
 */
static void load_lua_scripts(config_s *cfg)
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                load_lua_cb_script(cfg->lua, &cfg->callbacks[i]);
        }
}

static void free_callbacks(config_s *cfg)
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                sdsfree(cfg->callbacks[i].lua_file);
                sdsfree(cfg->callbacks[i].func_name);
        }
}

static void print_config(config_s *cfg)
{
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
                info("  file: %s function: %s",
                     cfg->callbacks[i].lua_file,
                     cfg->callbacks[i].func_name);
        }
        info("debug:");
        info("  verbosity: %d", cfg->debug.verbosity);
        info("Web:");
        info("  Listen Addr: %s", cfg->web.listen_addr);
        info("  Port: %d", cfg->web.port);
        info("  Doc Root: %s", cfg->web.docroot);
        info("  LUA Entry: %s", cfg->web.lua_entry);
}
