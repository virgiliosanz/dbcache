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
void     redis_async_free(redis_s *r);
void     redis_free(redis_s *r);
void     redis_default_cb(redisAsyncContext *c, void *r, void *data);
void     redis_trace_reply(redisReply *reply, int indent);

// --------------------------------------------------------------------------
// monitoring - async
void monitor_trace(redis_s *r, const query_s *qi, const bool is_hit,
                   const double duration, const char *ip_addr);
void monitor_cached(redis_s *r, const char *fingerprint);
void monitor_connection_opened(redis_s *r, const char *ip_addr);
void monitor_connection_closed(redis_s *r, const char *ip_addr);

// --------------------------------------------------------------------------
// caching - async
void cache_load(redis_s *r, const query_s *qi, redisCallbackFn *cb, void *d);
void cache_store_query(redis_s *r, const query_s *qi,
                       const dynamic_string_s *stream,
                       const double duration_millis, const size_t ttl);
void cache_store_fingerprint(redis_s *r, const query_s *qi);

// caching - async -> Called by lua on lua.[ch]
void cache_clean_for_table(redis_s *r, const char *table_name,
                           const char *fired_by, const char *exceptions);

// --------------------------------------------------------------------------
// reporting - async -> Called by lua on lua.[ch]
//
size_t reporting_connections(redis_s *r);
double reporting_hit_ratio(redis_s *r, const size_t last_x_secs);
size_t reporting_queries_per_sec(redis_s *r, const size_t last_x_secs);

redisReply *reporting_mrange(redis_s *r, const size_t last_x_secs,
                             const size_t n, const char *aggregation,
                             const char *reduce, const char *filter,
                             const char *groupby);

//--------------------- graphs -> dasboard
// group by hit_or_miss filter by request
#define reporting_hit_and_miss(r, last_x_secs, n)                         \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "type=request", \
                         "hit_or_miss")

// group by ip filter by requests
#define reporting_by_ips(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "type=request", "ip")

// group by sql filter by requests
#define reporting_by_sql(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "type=request", "sql")

// group by fingerprint filter by request
#define reporting_requests_by_fingerprints(r, last_x_secs, n)             \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "type=request", \
                         "fingerprint")

// group by fingerprint filter by timings
#define reporting_timings_by_fingerprints(r, last_x_secs, n)             \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "type=timing", \
                         "fingerprint")

// group by cache action filter by cache action
#define reporting_cache_by_action(r, last_x_secs, n)                    \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "type=cache", \
                         "action")

// group by fingerprint filter by cache action
#define reporting_cache_by_fingerprints(r, last_x_secs, n)              \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "type=cache", \
                         "fingerprint")

//--------------------- lists -> table report
// filter by type=request & hit_or_miss=miss group by fingerprint
#define reporting_misses_by_fingerprints(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "sum", "sum",   \
                         "type=request hit_or_miss=miss", "fingerprint")

// filter by type request & hit_or_miss=hit group by fingerprint
#define reporting_hits_by_fingerprints(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "sum", "sum", \
                         "type=request hit_or_miss=hit", "fingerprint")

// filter by type=cache action=cached group by fingerprint
#define reporting_cached_by_fingerprints(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "sum", "sum",   \
                         "type=cache action=cached", "fingerprint")

// filter by type=cache action=clean group by fingerprint
#define reporting_cleans_by_fingerprints(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "sum", "sum",   \
                         "type=cache action=clean", "fingerprint")
