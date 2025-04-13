#pragma once

#include <event2/bufferevent.h>

typedef struct redisAsyncContext redisAsyncContext;

#include <core/string.h>

#include <dbcache/config.h>
#include <dbcache/redis_keys.h>

typedef struct query query_s;

/**
 * It is the basic cache data:
 * - prefix, lua and lua_callbacks comes from config
 *
 * - Internal tables are tables that the database uses internally and we aren't
 * goint to cache. They are passed by database implemnentation when call
 * cache_add_internal_tables. This list, as an string, is then used in
 * cache_has_internal_tables...
 */
typedef struct cache {
        redisAsyncContext *redis;
        const char        *prefix; // redis prefix for this "proxy"

        // define the keys here so we can reuse and delete all at once
        char key_query[KEY_MAX_SIZE];
        char key_fingerprint[KEY_MAX_SIZE];
        char key_queries_in_fingerprint[KEY_MAX_SIZE];
        char key_tables_in_fingerprint[KEY_MAX_SIZE];
        char key_fingerprints_in_table[KEY_MAX_SIZE];
        char key_fingerprints_in_type[KEY_MAX_SIZE];
        char key_tables_list[KEY_MAX_SIZE];

} cache_s;

cache_s *cache_new(const char *prefix, redisAsyncContext *redis);
void     cache_free(cache_s *cache);

/**
 * Load query cached data from redis. It returns only the "binary" data of the
 * query in a valid already created dynamic_string_array_s struct. It resets it
 * before...
 */
#define cache_load(cache, qi, callback, callback_data)                \
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix,        \
                        qi->fingerprint);                             \
        KEY_QUERY(cache->key_query, cache->key_fingerprint, qi->key); \
        REDIS_ASYNC_RUNCHECK(cache->redis, callback, callback_data,   \
                             "HGET %s cache_data", cache->key_query);

// ============================================================
// Callbacks to be exported to lua on lua.[ch]
void cache_store_query(cache_s *cache, const query_s *qi,
                       const dynamic_string_s *stream,
                       const double duration_millis, const size_t ttl);
void cache_store_fingerprint(cache_s *cache, const query_s *qi);

void cache_clean_for_table(cache_s *cache, const char *table_name);
void cache_clean_for_fingerprint(cache_s *cache, const char *fingerprint);
void cache_clean_query(cache_s *cache, const query_s *qi);
