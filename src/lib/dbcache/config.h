#pragma once

#include <lualib.h>
#include <time.h>

#include <core/dbg.h>

#include <dbcache/generics.h>

typedef struct conf_redis {
        char *host;
        int   port;
        char *username;
        char *password;
        int   connect_timeout;
        int   net_readwrite_timeout;
        int   num_redis_socks;
        int   connect_failure_retry_delay;
        char *key_prefix;
} conf_redis_s;

typedef struct conf_proxy {
        char *listen_addr;
        int   listen_port;
        char *remote_host;
        int   remote_port;
        char *db_name;
        char *db_version;

        database_type_e db;
} conf_proxy_s;

typedef struct conf_callback {
        char  *lua_file;
        char  *func_name;
        time_t last_modified;
} conf_callback_s;

typedef struct conf_debug {
        dbg_level_s verbosity;
} conf_debug_s;

typedef struct conf_web {
        char *listen_addr;
        int   port;
        char *docroot;
        char *lua_index; // There should be a lua func called index...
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
void      conf_free(config_s *cfg);
void      config_to_log(config_s *cfg);
