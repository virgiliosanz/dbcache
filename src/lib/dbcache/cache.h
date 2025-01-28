#pragma once

#include <core/dbg.h>
#include <dbcache/config.h>
#include <hiredis.h>

typedef struct cache {
    redisContext *c;
    sds           prefix;
    size_t        default_ttl;
} cache_t;

cache_t *cache_new(config_t *cfg);
void     cache_free(cache_t *cache);
