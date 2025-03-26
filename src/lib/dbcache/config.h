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
} conf_redis_s;

typedef struct conf_proxy {
        sds listen_addr;
        int listen_port;
        sds remote_host;
        int remote_port;
        sds db_name;
        sds db_version;
} conf_proxy_s;

typedef struct conf_callback {
        sds    lua_file;
        sds    func_name;
        time_t last_modified;
} conf_callback_s;

typedef struct conf_debug {
        dbg_level_s verbosity;
} conf_debug_s;

typedef struct conf_web {
        sds listen_addr;
        int port;
        sds docroot;
        sds lua_entry;
} conf_web_s;

typedef struct config {
        lua_State      *lua;
        conf_redis_s    redis;
        conf_proxy_s    proxy;
        conf_callback_s callbacks[QUERY_TYPES_N];
        conf_debug_s    debug;
        conf_web_s      web;
} config_s;

config_s *conf_load(const char *file);
void      conf_reload_callbacks(config_s *cfg);
void      conf_free(config_s *cfg);
