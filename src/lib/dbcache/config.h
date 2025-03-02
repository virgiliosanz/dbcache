#pragma once

#include <lualib.h>
#include <sds.h>

#include <core/dbg.h>

#include <dbcache/query.h>

typedef struct conf_redis {
        sds host;
        int port;
        sds username;
        sds password;
        int connect_timeout;
        int net_readwrite_timeout;
        int num_redis_socks;
        int connect_failure_retry_delay;
        sds key_prefix;
} conf_redis_t;

typedef struct conf_proxy {
        sds listen_addr;
        int listen_port;
        sds remote_host;
        int remote_port;
        sds db_name;
        sds db_version;
} conf_proxy_t;

typedef struct conf_callback {
        sds    lua_file;
        sds    func_name;
        time_t last_modified;
} conf_callback_t;

typedef struct conf_debug {
        dbg_level_t verbosity;
} conf_debug_t;

typedef struct config {
        lua_State      *lua;
        conf_redis_t    redis;
        conf_proxy_t    proxy;
        conf_callback_t callbacks[QUERY_TYPES_N];
        conf_debug_t    debug;
} config_t;

config_t *conf_load(const char *file);
void      conf_reload_callbacks(config_t *cfg);
void      conf_free(config_t *cfg);
