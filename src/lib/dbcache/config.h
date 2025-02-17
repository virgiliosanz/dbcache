#pragma once

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <sds.h>
#include <stdbool.h>

typedef struct conf_redis {
    sds host;
    int port;
    sds username;
    sds password;
    int timeout;
} conf_redis_t;

typedef struct conf_proxy {
    sds listen_addr;
    int listen_port;
    sds remote_host;
    int remote_port;
    sds db_name;
    sds db_version;
} conf_proxy_t;

typedef struct conf_cache {
    sds    key_prefix;
    size_t default_ttl; /* microseconds */
} conf_cache_t;

typedef struct conf_callback {
    sds    lua_file;
    sds    func_name;
    time_t last_modified;
} conf_callback_t;

typedef struct conf_callbacks {
    conf_callback_t on_select;
    conf_callback_t on_insert;
    conf_callback_t on_update;
    conf_callback_t on_delete;
    conf_callback_t on_create;
    conf_callback_t on_alter;
    conf_callback_t on_drop;
    conf_callback_t on_procedure;
} conf_callbacks_t;

typedef struct conf_debug {
    int level;
    sds logs_path;
} conf_debug_t;

typedef struct config {
    lua_State *lua;

    conf_redis_t     redis;
    conf_proxy_t     proxy;
    conf_cache_t     cache;
    conf_callbacks_t callbacks;
    conf_debug_t     debug;
} config_t;

config_t *theConfig(void);
bool      conf_read_lua(lua_State *L);
void      conf_reload_callbacks(void);
void      conf_free(void);
