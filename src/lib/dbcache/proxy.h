#pragma once

#include <dbcache/config.h>
#include <dbcache/db/common.h>

typedef struct proxy {
    db_protocol_t *dbps;
    size_t         connections;
    config_t      *cfg;
} proxy_t;

// have a look at libevent: buffer.c define EVBUFFER_MAX_READ_DEFAULT
#define PROXY_BUFFER_SIZE (4096)
bool proxy_serve(void);
