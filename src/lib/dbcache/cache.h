#pragma once

#include <event2/bufferevent.h>

#include <dbcache/config.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>

// TODO: Mover cache_data to data in particular db implementation
//  Define the max number of streams that we can process
//  Using this limit, means that the maximun server response can be
//  about 4 Mb = 4096 * 1024
#define MAX_STREAMS (1024)

typedef struct cache_data {
        size_t n; // number of streams to be sent to the client from cache
        size_t ids[MAX_STREAMS]; // streams from server orderer
} cache_data_t;

typedef struct cache {
        redis_instance_t *inst;   // redis pool instance
        const sds         prefix; // redis prefix for this "proxy"

        // Internal database tables to be ignored
        sds internal_tables;

        // Lua Setup
        lua_State             *lua;
        const conf_callback_t *lua_cbs[QUERY_TYPES_N];
} cache_t;

cache_t *cache_new(const config_t *cfg, redis_instance_t *inst);
void     cache_free(cache_t *cache);

// Expects a list of tables in a string....
void cache_add_internal_tables(cache_t *cache, const char *internal_tables);

bool cache_query_stored(const cache_t *cache, const query_info_t *qi);
bool cache_has_internal_tables(const cache_t *cache, const query_info_t *qi);
bool cache_is_cacheable(const cache_t *cache, const query_info_t *qi);
bool cache_aside(cache_t            *cache,
                 const query_info_t *qi,
                 struct bufferevent *client_bev);

// ============================================================
// Callbacks to be exported to lua on lua.[ch]
void cache_store_query(cache_t            *cache,
                       const query_info_t *qi,
                       const sds_array_t  *streams,
                       const size_t        ttl);
void cache_clean_for_table(cache_t            *cache,
                           const query_info_t *qi,
                           const char         *table_name);
void cache_clean_for_fingerprint(cache_t *cache, const char *fingerprint);
void cache_clean_query(cache_t *cache, const query_info_t *qi);

// ============================================================
// Monitoring?
