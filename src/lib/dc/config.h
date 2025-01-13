#pragma once

#include <stdint.h>

#define DC_CONF_ENV_INIT_LUA "DBCACHE_INIT_LUA"
#define DC_CONF_DEFAULT_INIT_LUA "etc/init.lua"

typedef struct dc_config_s {
    struct {
        char    *host;
        uint16_t port;
        char    *username;
        char    *password;
        uint8_t  timeout; // In seconds
    } redis;

    struct {
        char    *listen_addr;
        uint16_t listen_port;

        char    *remote_host;
        uint16_t remote_port;

        uint16_t read_timeout;
        uint16_t write_timeout;

        char *db_name;
        char *db_version;
    } proxy;

    const char *cfg_file;
} dc_config_t;

const char        *dc_cfg_find_config_file(int argc, char *argv[]);
const dc_config_t *dc_config_load(const char *cfg_file);
const dc_config_t *dc_conf(void);
