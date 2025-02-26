#pragma once

#include <event2/bufferevent.h>

#include <dbcache/config.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>

typedef struct cache cache_t;

cache_t *cache_new(const config_t *cfg, redis_instance_t *inst);
void     cache_free(cache_t *cache);
void     cache_add_server_request(cache_t     *cache,
                                  const char  *stream,
                                  const size_t n);

// Expects a list of tables in a string....
void cache_add_internal_tables(cache_t *cache, const char *internal_tables);

void cache_new_session(cache_t *cache, const query_info_t *qi);
bool cache_query_stored(cache_t *cache, const query_info_t *qi);
bool cache_is_cacheable(cache_t *cache, const query_info_t *qi);
bool cache_aside(cache_t *cache, struct bufferevent *client_bev);

void cache_exec_lua_callback(cache_t *cache); // exec lua on just end stream on
                                              // data from server and query

// ============================================================
// Callbacks to be exported to lua on lua.[ch]
void cache_store_query(cache_t *cache, const size_t ttl);
