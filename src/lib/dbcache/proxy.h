#pragma once

#include <dbcache/config.h>
#include <dbcache/redis.h>

typedef struct proxy {
        size_t            last_conn;
        size_t            live_conns;
        const config_t   *cfg;
        redis_instance_t *inst;
} proxy_t;

// have a look at libevent: buffer.c define EVBUFFER_MAX_READ_DEFAULT
#define PROXY_BUFFER_SIZE (4096)
void proxy_serve(const config_t *cfg, redis_instance_t *inst);
