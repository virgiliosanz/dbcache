#include <core/dbg.h>
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <sys/stat.h>

/** Global/Singleton config accessed from the function theConfig */
config_t CFG;

// Helper functions
static void read_redis_config(lua_State *L, conf_redis_t *redis);
static void read_proxy_config(lua_State *L, conf_proxy_t *proxy);
static void read_cache_config(lua_State *L, conf_cache_t *cache);
static void read_callbacks_config(lua_State *L, conf_callbacks_t *cb);
static void free_callbacks(void);

static void   load_lua_cb_script(conf_callback_t *cb);
static void   load_lua_scripts(void);
static time_t modified_time_for_file(const char *filename);

// API implementation
config_t *theConfig(void) { return &CFG; }

/**
 * Reads lua config and fills the config_t structure into the global var
 */
bool conf_read_lua(lua_State *L)
{
    check(L, "lua object is null");

    debug("reading config from lua object");

    lua_getglobal(L, "Config");
    check(lua_istable(L, -1), "Invalid LUA conf");
    lua_pushnil(L);
    lua_pop(L, 1);

    CFG.lua = L;

    debug("lua - reading redis config");
    lua_getfield(L, -1, "redis");
    if (lua_istable(L, -1)) {
        read_redis_config(L, &CFG.redis);
    } else {
        log_warn("Entry '%s' is not a lua struct/table", "redis");
    }
    lua_pop(L, 1);

    debug("lua - reading proxy config");
    lua_getfield(L, -1, "proxy");
    if (lua_istable(L, -1)) {
        read_proxy_config(L, &CFG.proxy);
    } else {
        log_warn("Entry '%s' is not a lua struct/table", "proxy");
    }
    lua_pop(L, 1);

    debug("lua - reading cache config");
    lua_getfield(L, -1, "cache");
    if (lua_istable(L, -1)) {
        read_cache_config(L, &CFG.cache);
    } else {
        log_warn("Entry '%s' is not a lua struct/table", "cache");
    }
    lua_pop(L, 1);

    debug("lua - reading callbacks config");
    lua_getfield(L, -1, "callbacks");
    if (lua_istable(L, -1)) {
        read_callbacks_config(L, &CFG.callbacks);
    } else {
        log_warn("Entry '%s' is not a lua struct/table", "callbacks");
    }
    lua_pop(L, 1);

    lua_pop(L, 1);

    debug("lua - reading callback scripts");
    load_lua_scripts();

    debug("lua - read configuration complete");
    return true;

error:
    lua_pop(L, 1);
    return false;
}

void conf_reload_callbacks(void)
{
    time_t mtime = 0;

#define load_if_modified(cb)                                                   \
    mtime = modified_time_for_file(cb.lua_file);                               \
    if (cb.last_modified < mtime) {                                            \
        log_info("reloading '%s' timestamps differ %ld < %ld",                 \
                 cb.lua_file,                                                  \
                 cb.last_modified,                                             \
                 mtime);                                                       \
        load_lua_cb_script(&cb);                                               \
    }

    load_if_modified(CFG.callbacks.on_select);
    load_if_modified(CFG.callbacks.on_insert);
    load_if_modified(CFG.callbacks.on_update);
    load_if_modified(CFG.callbacks.on_delete);
    load_if_modified(CFG.callbacks.on_create);
    load_if_modified(CFG.callbacks.on_alter);
    load_if_modified(CFG.callbacks.on_drop);
    load_if_modified(CFG.callbacks.on_procedure);

#undef load_if_modified
}
void conf_free(void)
{
    sdsfree(CFG.redis.host);
    sdsfree(CFG.redis.username);
    sdsfree(CFG.redis.password);

    sdsfree(CFG.proxy.listen_addr);
    sdsfree(CFG.proxy.remote_host);
    sdsfree(CFG.proxy.db_name);
    sdsfree(CFG.proxy.db_version);

    sdsfree(CFG.cache.key_prefix);

    free_callbacks();
}

/******************************************
 * HELPER FUNCTIOS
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

#define GET_REF(field, name)                                                   \
    lua_getfield(L, -1, name);                                                 \
    if (lua_isfunction(L, -1)) {                                               \
        field = luaL_ref(L, LUA_REGISTRYINDEX);                                \
    } else {                                                                   \
        lua_pop(L, 1);                                                         \
        field = LUA_NOREF;                                                     \
        log_warn("Callback '%s' is empty.", name);                             \
    }

static void read_redis_config(lua_State *L, conf_redis_t *redis)
{
    GET_STRING(redis->host, "host");
    GET_INT(redis->port, "port");
    GET_STRING(redis->username, "username");
    GET_STRING(redis->password, "password");
    GET_INT(redis->timeout, "timeout");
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

static void read_cache_config(lua_State *L, conf_cache_t *cache)
{
    GET_STRING(cache->key_prefix, "key_prefix");
    GET_INT(cache->default_ttl, "default_ttl");
}

time_t modified_time_for_file(const char *filename)
{
    struct stat attr;
    if (stat(filename, &attr) == 0) {
        return attr.st_mtime;
    }
    return 0;
}

// Función para leer las referencias de "callbacks"
static void read_callbacks_config(lua_State *L, conf_callbacks_t *cb)
{
#define fill_callback(callback, name)                                          \
    lua_getfield(L, -1, name);                                                 \
    if (lua_isstring(L, -1)) {                                                 \
        callback.lua_file = sdsnew(luaL_checkstring(L, -1));                   \
    }                                                                          \
    lua_pop(L, 1);                                                             \
    callback.func_name     = sdsnew(name);                                     \
    callback.last_modified = 0;

    fill_callback(cb->on_select, "on_select");
    fill_callback(cb->on_insert, "on_insert");
    fill_callback(cb->on_update, "on_update");
    fill_callback(cb->on_delete, "on_delete");
    fill_callback(cb->on_create, "on_create");
    fill_callback(cb->on_alter, "on_alter");
    fill_callback(cb->on_drop, "on_drop");
    fill_callback(cb->on_procedure, "on_procedure");

#undef fill_callback
}

static void load_lua_cb_script(conf_callback_t *cb)
{
    lua_State *L = CFG.lua;

    int s = luaL_dofile(L, cb->lua_file);
    check(s == LUA_OK,
          "Error loading '%s': %s\n",
          cb->lua_file,
          lua_tostring(L, -1));

    lua_getglobal(L, cb->func_name);
    check(lua_isfunction(L, -1),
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
    load_lua_cb_script(&CFG.callbacks.on_select);
    load_lua_cb_script(&CFG.callbacks.on_insert);
    load_lua_cb_script(&CFG.callbacks.on_update);
    load_lua_cb_script(&CFG.callbacks.on_delete);
    load_lua_cb_script(&CFG.callbacks.on_create);
    load_lua_cb_script(&CFG.callbacks.on_alter);
    load_lua_cb_script(&CFG.callbacks.on_drop);
    load_lua_cb_script(&CFG.callbacks.on_procedure);
}

static void free_callbacks(void)
{
#define free_callback(cb)                                                      \
    sdsfree(cb.lua_file);                                                      \
    sdsfree(cb.func_name)

    free_callback(CFG.callbacks.on_select);
    free_callback(CFG.callbacks.on_insert);
    free_callback(CFG.callbacks.on_update);
    free_callback(CFG.callbacks.on_delete);
    free_callback(CFG.callbacks.on_create);
    free_callback(CFG.callbacks.on_alter);
    free_callback(CFG.callbacks.on_drop);
    free_callback(CFG.callbacks.on_procedure);

#undef free_callback
}

#undef GET_REF
#undef GET_STRING
#undef GET_INT
