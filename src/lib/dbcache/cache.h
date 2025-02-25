#pragma once

#include "redis.h"
#include <event2/bufferevent.h>

#include <dbcache/config.h>
#include <dbcache/query.h>

typedef struct cache cache_t;

cache_t *cache_new(const config_t *cfg, redis_instance_t *inst);
void     cache_free(cache_t *cache);
void     cache_add_server_request(cache_t     *cache,
                                  const char  *stream,
                                  const size_t n);
// void     cache_add_client_request(cache_t     *cache,
//                                  const char  *stream,
//                                  const size_t n);
void cache_new_session(cache_t *cache, sds sql);
bool cache_aside(cache_t *cache, struct bufferevent *client_bev);
void cache_exec_lua_callback(cache_t *cache);

// Callbacks called from lua
void cache_store_query(cache_t *cache, const size_t ttl);
