#pragma once

#include <stdint.h>

#define DC_CONF_ENV_INIT_LUA "DBCACHE_INIT_LUA"
#define DC_CONF_DEFAULT_INIT_LUA "etc/init.lua"

typedef struct dc_dredis_conf_s {
    char    *host;
    uint16_t port;
    char    *username;
    char    *password;
    uint8_t  timeout; // In seconds

} dc_redis_conf_t;

typedef struct dc_proxy_conf_s {
    uint16_t listen_port;

    char    *remote_host;
    uint16_t remote_port;

    uint16_t read_timeout;
    uint16_t write_timeout;

    char *db_name;
    char *db_version;
} dc_proxy_conf_t;

typedef struct dc_config_s {
    dc_redis_conf_t *redis;
    dc_proxy_conf_t *proxy;
} dc_config_t;

const char  *conf_find_config_file(int argc, char *argv[]);
dc_config_t *conf_load(const char *config_file);
void         conf_free(dc_config_t *cfg);
