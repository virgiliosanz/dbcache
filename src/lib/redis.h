#pragma once

#include <stdbool.h>

#include <async.h>
#include <hiredis.h>

#include <event2/bufferevent.h>

typedef struct query          query_s;
typedef struct dynamic_string dynamic_string_s;
typedef struct lua_db_session lua_db_session_s;
typedef struct conf_redis     conf_redis_s;

typedef struct redis {
        redisAsyncContext *ac;
        redisContext      *sc;
        const char        *key_prefix;
} redis_s;

// --------------------------------------------------------------------------
// redis
redis_s *redis_alloc(const conf_redis_s *cfg);
redis_s *redis_async_alloc(const conf_redis_s *cfg, struct event_base *base);
void     redis_free(redis_s *r);
void     redis_default_cb(redisAsyncContext *c, void *r, void *data);

// --------------------------------------------------------------------------
// monitoring
void monitor_trace(redis_s *r, const query_s *qi, const bool is_hit,
                   const double duration, const char *ip_addr);
void monitor_cached(redis_s *r, const char *fingerprint);
void monitor_cleaned(redis_s *r, const char *fingerprint, size_t n);
void monitor_connection_opened(redis_s *r, const char *ip_addr);
void monitor_connection_closed(redis_s *r, const char *ip_addr);

// --------------------------------------------------------------------------
// caching
void cache_load(redis_s *r, const query_s *qi, redisCallbackFn *cb, void *d);
void cache_store_query(redis_s *r, const query_s *qi,
                       const dynamic_string_s *stream,
                       const double duration_millis, const size_t ttl);
void cache_store_fingerprint(redis_s *r, const query_s *qi);

// Called by lua on lua.[ch]
void cache_clean_for_table(redis_s *r, const char *table_name);
void cache_clean_for_fingerprint(redis_s *r, const query_s *qi);
void cache_clean_query(redis_s *r, const query_s *qi);

// --------------------------------------------------------------------------
// reporting

// Called by lua at webconsole
