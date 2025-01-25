#pragma once

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <sds.h>
#include <stdbool.h>

#define MAX_CONFIG_ENTRIES 16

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

typedef struct conf_callbacks {
    int on_select;
    int on_insert;
    int on_update;
    int on_create;
    int on_alter;
    int on_procedure;
} conf_callbacks_t;

typedef struct conf_entry {
    sds              key;
    lua_State       *lua;
    conf_redis_t     redis;
    conf_proxy_t     proxy;
    conf_cache_t     cache;
    conf_callbacks_t callbacks;
} conf_entry_t;

typedef struct config {
    int          n;
    conf_entry_t entries[MAX_CONFIG_ENTRIES];
} config_t;

bool            conf_read_lua(lua_State *L);
const config_t *theConfig(void);
