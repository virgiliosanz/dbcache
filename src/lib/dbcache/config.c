#include <core/dbg.h>
#include <dbcache/config.h>

config_t CFG;

const config_t *theConfig(void) { return &CFG; }

/* helpers to get data from lua */
#define GET_STRING(field, name)                                                \
    lua_getfield(L, -1, name);                                                 \
    if (lua_isstring(L, -1)) {                                                 \
        field = sdsnew(luaL_checkstring(L, -1));                               \
                                                                               \
    } else {                                                                   \
        log_info("'%s', is empty", name);                                      \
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
        log_warn("'%s' is empty.", name);                                      \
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

// Función para leer las referencias de "callbacks"
static void read_callbacks_config(lua_State *L, conf_callbacks_t *cb)
{

    GET_REF(cb->on_select, "on_select");
    GET_REF(cb->on_insert, "on_insert");
    GET_REF(cb->on_update, "on_update");
    GET_REF(cb->on_create, "on_create");
    GET_REF(cb->on_alter, "on_alter");
    GET_REF(cb->on_procedure, "on_procedure");
}

#undef GET_REF
#undef GET_STRING
#undef GET_INT

/**
 * Reads lua config and fills the config_t structure into the global var
 */
bool conf_read_lua(lua_State *L)
{
    conf_entry_t *entry;

    lua_getglobal(L, "Config");
    check(lua_istable(L, -1), "Invalid LUA conf");
    lua_pushnil(L);

    CFG.n = 0;
    while (lua_next(L, -2) != 0) {
        check(lua_istable(L, -1), "Error reading config..");

        entry      = &CFG.entries[CFG.n];
        entry->key = sdsnew(lua_tostring(L, -2));
        log_info("reading config for: %s", entry->key);

        entry->lua = L;

        lua_getfield(L, -1, "redis");
        if (lua_istable(L, -1)) {
            read_redis_config(L, &entry->redis);
        } else {
            log_warn("Entry '%s' is not a lua struct/table", "redis");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "proxy");
        if (lua_istable(L, -1)) {
            read_proxy_config(L, &entry->proxy);
        } else {
            log_warn("Entry '%s' is not a lua struct/table", "proxy");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "cache");
        if (lua_istable(L, -1)) {
            read_cache_config(L, &entry->cache);
        } else {
            log_warn("Entry '%s' is not a lua struct/table", "cache");
        }
        lua_pop(L, 1);

        lua_getfield(L, -1, "callbacks");
        if (lua_istable(L, -1)) {
            read_callbacks_config(L, &entry->callbacks);
        } else {
            log_warn("Entry '%s' is not a lua struct/table", "callbacks");
        }
        lua_pop(L, 1);

        /* Next config entry*/
        lua_pop(L, 1);
        CFG.n++;
        check(MAX_CONFIG_ENTRIES != CFG.n,
              "Too many configs = %d",
              MAX_CONFIG_ENTRIES);
    }

    lua_pop(L, 1);
    return true;

error:
    lua_pop(L, 1);
    return false;
}
