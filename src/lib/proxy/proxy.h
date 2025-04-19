#pragma once

#include <common/config.h>

typedef struct proxy {
        size_t             last_conn;
        size_t             live_conns;
        config_s          *cfg;
        struct event_base *evbase;
} proxy_s;

void proxy_serve(config_s *cfg);
