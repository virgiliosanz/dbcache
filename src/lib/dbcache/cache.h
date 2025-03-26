#pragma once

#include <event2/bufferevent.h>

#include <dbcache/config.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>
#include <dbcache/redis_keys.h>

/**
 * Define the max number of streams that we can process
 * Using this limit, means that the maximun server response can be
 * about 4 Mb = 4096 * 1024
 */
#define MAX_STREAMS (1024)

/**
 * Structure to "index" the data comming from redis cache.
 * So the data is ordered by the order it has from server responses.
 */
typedef struct cache_data {
        size_t n; // number of streams to be sent to the client from cache
        size_t ids[MAX_STREAMS]; // streams from server orderer
} cache_data_s;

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
        redis_instance_s *inst;   // redis pool instance
        const sds         prefix; // redis prefix for this "proxy"

        // define the keys here so we can reuse and delete all at once
        char key_query[KEY_MAX_SIZE];
        char key_fingerprint[KEY_MAX_SIZE];
        char key_queries_in_fingerprint[KEY_MAX_SIZE];
        char key_tables_in_fingerprint[KEY_MAX_SIZE];
        char key_fingerprints_in_table[KEY_MAX_SIZE];
        char key_fingerprints_in_type[KEY_MAX_SIZE];
        char key_tables_list[KEY_MAX_SIZE];

        // Lua Setup
        lua_State             *lua;
        const conf_callback_s *lua_cbs[QUERY_TYPES_N];
} cache_s;

cache_s *cache_new(const config_s *cfg, redis_instance_s *inst);
void     cache_free(cache_s *cache);

// Expects a list of tables in a string....
bool cache_query_stored(cache_s *cache, const query_info_s *qi);
bool cache_fingerprint_stored(cache_s *cache, const query_info_s *qi);

bool cache_is_cacheable(cache_s *cache, const query_info_s *qi);

bool cache_aside(cache_s            *cache,
                 const query_info_s *qi,
                 struct bufferevent *client_bev);

// ============================================================
// Callbacks to be exported to lua on lua.[ch]
void cache_store_query(cache_s            *cache,
                       const query_info_s *qi,
                       const sds_array_s  *streams,
                       const double        duration_millis,
                       const size_t        ttl);
void cache_store_fingerprint(cache_s *cache, const query_info_s *qi);

void cache_clean_for_table(cache_s *cache, const char *table_name);
void cache_clean_for_fingerprint(cache_s *cache, const char *fingerprint);
void cache_clean_query(cache_s *cache, const query_info_s *qi);
