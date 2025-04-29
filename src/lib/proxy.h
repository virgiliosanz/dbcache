#pragma once

#include <async.h>
#include <hiredis.h>

typedef struct config config_s;
typedef struct redis  redis_s;

typedef struct proxy {
        config_s          *cfg;
        ssize_t            last_conn;
        struct event_base *evbase;
        redis_s           *r;
} proxy_s;

void proxy_serve(config_s *cfg);
