#pragma once
#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <stdint.h>

typedef struct app_proxy {
    char *(*get_sql_stmt)(const uint8_t *stream);
    char *(*from_server)(const uint8_t *stream);

} app_proxy_t;

typedef struct app {
    lua_State      *L;
    const config_t *conf;
    size_t          n_proxies;
    app_proxy_t     proxies[MAX_CONFIG_ENTRIES];
} app_t;

const app_t *theApp(void);
bool         app_load(int argc, char *argv[]);
