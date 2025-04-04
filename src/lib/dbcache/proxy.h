#pragma once

#include <dbcache/config.h>

typedef struct proxy {
        size_t          last_conn;
        size_t          live_conns;
        const config_s *cfg;
} proxy_s;

void proxy_serve(const config_s *cfg);
