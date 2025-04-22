#pragma once

#include <async.h>
#include <hiredis.h>

typedef struct monitor monitor_s;
typedef struct config  config_s;

typedef struct proxy {
        config_s          *cfg;
        ssize_t            last_conn;
        struct event_base *evbase;
        monitor_s         *mon;
        redisAsyncContext *redis;
} proxy_s;

void proxy_serve(config_s *cfg);
