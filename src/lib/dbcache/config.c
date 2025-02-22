#include <sys/stat.h>

#include <core/dbg.h>

#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <dbcache/query.h>

/** Global/Singleton config accessed from the function theConfig */
config_t CFG;

char *CB_NAMES[] = {"on_unknown",
                    "on_select",
                    "on_insert",
                    "on_update",
                    "on_delete",
                    "on_create",
                    "on_alter",
                    "on_drop",
                    "on_procedure"};

// Helper functions
static void read_redis_config(lua_State *L, conf_redis_t *redis);
static void read_proxy_config(lua_State *L, conf_proxy_t *proxy);
static void read_debug_config(lua_State *L, conf_debug_t *debug);

static void read_callbacks_config(lua_State *L, conf_callback_t cb[]);
static void free_callbacks(void);

static void load_lua_cb_script(conf_callback_t *cb);
static void load_lua_scripts(void);

static time_t modified_time_for_file(const char *filename);

// API implementation
config_t *theConfig(void) { return &CFG; }

/**
 * Reads lua config and fills the config_t structure into the global var
 */
bool conf_read_lua(lua_State *L)
{
    error_if(L == NULL, error, "lua object is null");

    trace("reading config from lua object");

    lua_getglobal(L, "Config");
    error_if(!lua_istable(L, -1), error, "Invalid LUA conf");
    lua_pushnil(L);
    lua_pop(L, 1);

    CFG.lua = L;

    trace("lua - reading redis config");
    lua_getfield(L, -1, "redis");
    if (lua_istable(L, -1)) {
        read_redis_config(L, &CFG.redis);
    } else {
        warn("Entry '%s' is not a lua struct/table", "redis");
    }
    lua_pop(L, 1);

    trace("lua - reading proxy config");
    lua_getfield(L, -1, "proxy");
    if (lua_istable(L, -1)) {
        read_proxy_config(L, &CFG.proxy);
    } else {
        warn("Entry '%s' is not a lua struct/table", "proxy");
    }
    lua_pop(L, 1);

    trace("lua - reading debug config");
    lua_getfield(L, -1, "debug");
    if (lua_istable(L, -1)) {
        read_debug_config(L, &CFG.debug);
    } else {
        warn("Entry '%s' is not a lua struct/table", "debug");
    }
    lua_pop(L, 1);

    trace("lua - reading callbacks config");
    lua_getfield(L, -1, "callbacks");
    if (lua_istable(L, -1)) {
        read_callbacks_config(L, CFG.callbacks);
    } else {
        warn("Entry '%s' is not a lua struct/table", "callbacks");
    }
    lua_pop(L, 1);

    lua_pop(L, 1);
    trace("lua - reading callback scripts");
    load_lua_scripts();

    trace("lua - read configuration complete");
    return true;

error:
    lua_pop(L, 1);
    return false;
}

void conf_reload_callbacks(void)
{
    time_t mtime = 0;

    for (size_t i = 0; i < QUERY_TYPES_N; i++) {

        if (!CFG.callbacks[i].lua_file) continue;
        if (sdslen(CFG.callbacks[i].lua_file) == 0) continue;

        mtime = modified_time_for_file(CFG.callbacks[i].lua_file);
        if (CFG.callbacks[i].last_modified < mtime) {
            info("reloading '%s' timestamps differ %ld < %ld",
                 CFG.callbacks[i].lua_file,
                 CFG.callbacks[i].last_modified,
                 mtime);
            load_lua_cb_script(&CFG.callbacks[i]);
        }
    }
}

void conf_free(void)
{
    sdsfree(CFG.redis.host);
    sdsfree(CFG.redis.username);
    sdsfree(CFG.redis.password);
    sdsfree(CFG.redis.key_prefix);

    sdsfree(CFG.proxy.listen_addr);
    sdsfree(CFG.proxy.remote_host);
    sdsfree(CFG.proxy.db_name);
    sdsfree(CFG.proxy.db_version);

    sdsfree(CFG.debug.logs_path);

    free_callbacks();
}

/******************************************
 * HELPER FUNCTIONS
 ******************************************/
/* helpers to get data from lua */
#define GET_STRING(field, name)                                                \
    lua_getfield(L, -1, name);                                                 \
    if (lua_isstring(L, -1)) {                                                 \
        field = sdsnew(luaL_checkstring(L, -1));                               \
    }                                                                          \
    lua_pop(L, 1);

#define GET_INT(field, name)                                                   \
    lua_getfield(L, -1, name);                                                 \
    field = luaL_checkinteger(L, -1);                                          \
    lua_pop(L, 1);

static void read_redis_config(lua_State *L, conf_redis_t *redis)
{
    GET_STRING(redis->host, "host");
    GET_INT(redis->port, "port");
    GET_STRING(redis->username, "username");
    GET_STRING(redis->password, "password");
    GET_INT(redis->timeout, "timeout");
    GET_STRING(redis->key_prefix, "key_prefix");
}

// Función para leer la configuración de "proxy"
static void read_proxy_config(lua_State *L, conf_proxy_t *proxy)
{
    GET_STRING(proxy->listen_addr, "listen_addr");
    GET_INT(proxy->listen_port, "listen_port");
    GET_STRING(proxy->remote_host, "remote_host");
    GET_INT(proxy->remote_port, "remote_port");
    GET_STRING(proxy->db_name, "db_name");
    GET_STRING(proxy->db_version, "db_version");
}

static void read_debug_config(lua_State *L, conf_debug_t *debug)
{
    GET_STRING(debug->logs_path, "logs_path");
    GET_INT(debug->level, "level");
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
static void read_callbacks_config(lua_State *L, conf_callback_t cb[])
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

static void load_lua_cb_script(conf_callback_t *cb)
{
    lua_State *L = CFG.lua;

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
static void load_lua_scripts(void)
{
    for (size_t i = 0; i < QUERY_TYPES_N; i++) {
        load_lua_cb_script(&CFG.callbacks[i]);
    }
}

static void free_callbacks(void)
{
    for (size_t i = 0; i < QUERY_TYPES_N; i++) {
        sdsfree(CFG.callbacks[i].lua_file);
        sdsfree(CFG.callbacks[i].func_name);
    }
}
