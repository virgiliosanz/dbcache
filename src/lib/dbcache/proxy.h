#pragma once

#include <dbcache/config.h>

typedef struct proxy {
        size_t    last_conn;
        size_t    live_conns;
        config_s* cfg;
} proxy_s;

void proxy_serve(config_s* cfg);
