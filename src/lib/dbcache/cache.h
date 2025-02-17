#pragma once

#include <core/arrays.h>
#include <core/dbg.h>
#include <core/sds.h>
#include <dbcache/config.h>
#include <dbcache/query.h>
#include <hiredis.h>

typedef enum direction {
    DIRECTION_UNKNOWN,
    DIRECTION_SERVER,
    DIRECTION_CLIENT
} direction_t;

typedef struct cache_data {
    array_define(direction_t) dirs;
    sds_array_t *streams;
} cache_data_t;

typedef struct cache {
    redisContext *c;
    sds           prefix;
    size_t        default_ttl;
    cache_data_t  data;
} cache_t;

cache_t *cache_new(config_t *cfg);
void     cache_free(cache_t *cache);
void     cache_reset_data(cache_t *cache);
void     cache_add_request(cache_t          *cache,
                           const direction_t dir,
                           const char       *stream,
                           const size_t      n);

#define cache_last_request(cache)                                              \
    sds_array_get(cache->data.streams, sds_array_len(cache->data.streams) - 1)
