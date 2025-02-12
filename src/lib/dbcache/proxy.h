#pragma once

#include <dbcache/config.h>
#include <dbcache/db.h>

typedef struct proxy {
    db_protocol_t *dbps;
    size_t         connections;
    config_t      *cfg;
} proxy_t;

#define PROXY_BUFFER_SIZE (65536)
bool proxy_serve(void);
