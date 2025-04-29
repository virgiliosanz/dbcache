#pragma once

#include <stdbool.h>

#include <async.h>
#include <hiredis.h>

#include <event2/bufferevent.h>

/*
 * NOTE: First version won't have historic data. Use prometheus for that. We
 * then will have 24 hours live content aggregated by second
 *
 * timeseries monitoring:
 * - per fingerprint
 *   - metrics
 *     - hit
 *     - miss
 *     - query time
 *     - cached queries
 *     - clean queries
 *   - retention & aggregation
 *     - live (1sec * 12hours = 43.200 samples)
 *       - aggregation: 1 sec
 *       - retention: 12 hours
 *     - historic (5 min * 6 months = 51.840 samples)
 *       - aggregation: 5 mins
 *       - retention: 6 months
 *   - labels:
 *     - type: hit, miss, query time, cached, queries
 *     - retention: live
 *     - fingerprint: id
 *     - statment: select, insert, update, ...
 * - cache:
 *   - metrics:
 *     - cache cleaned
 *     - Added to cache
 *   - retention & aggregations:
 *     - Same "per fingerprint"
 *   - labels:
 *     - retention: live, historic
 *     - type: cleaned, # queries, Added to cache
 */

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
void monitor_trace(redis_s *r, const query_s *qi, bool is_hit, double duration);
void monitor_cached(redis_s *r, const char *fingerprint);
void monitor_cleaned(redis_s *r, const char *fingerprint, size_t n);
void monitor_connection_opened(redis_s *r);
void monitor_connection_closed(redis_s *r);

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
