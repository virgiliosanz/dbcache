#pragma once

#include <stdbool.h>

#include <async.h>
#include <hiredis.h>

#include <event2/bufferevent.h>

typedef struct query          query_s;
typedef struct dynamic_string dynamic_string_s;
typedef struct lua_db_session lua_db_session_s;
typedef struct conf_redis     conf_redis_s;

typedef struct redis_async {
        redisAsyncContext *ac;
        struct event_base *base;

        const char *key_prefix;
        size_t      pending_commands; // Pending wha
        bool        shutting_down; // Bandera para indicar que se está cerrando
} redis_async_s;

typedef struct redis_sync {
        redisContext *sc;
        const char   *key_prefix;
} redis_sync_s;

// --------------------------------------------------------------------------
// redis
redis_sync_s *redis_sync_alloc(const conf_redis_s *cfg);
void          redis_sync_free(redis_sync_s *r);

redis_async_s *redis_async_alloc(const conf_redis_s *cfg,
                                 struct event_base  *base);
void           redis_async_free(redis_async_s *r);

void *redis_cmd_sync(redis_sync_s *r, const char *fmt, ...);
int   redis_cmd_async(redis_async_s *r, redisCallbackFn *cb, void *data,
                      const char *fmt, ...);

void redis_async_default_cb(redisAsyncContext *c, void *r, void *data);
void redis_async_check_close(redis_async_s *r);
void redis_async_start_closing(redis_async_s *r);

void redis_trace_reply(redisReply *reply, int indent);

// --------------------------------------------------------------------------
// monitoring - async
void monitor_trace(redis_async_s *r, const query_s *qi, const bool is_hit,
                   const double duration, const char *ip_addr);
void monitor_cached(redis_async_s *r, const char *fingerprint);
void monitor_connection_opened(redis_async_s *r, const char *ip_addr);
void monitor_connection_closed(redis_async_s *r, const char *ip_addr);

// --------------------------------------------------------------------------
// caching - async
void cache_load(redis_async_s *r, const query_s *qi, redisCallbackFn *cb,
                void *d);
void cache_store_query(redis_async_s *r, const query_s *qi,
                       const dynamic_string_s *stream,
                       const double duration_millis, const size_t ttl_in_secs);
void cache_store_fingerprint(redis_async_s *r, const query_s *qi);
void cache_clean_for_table(redis_async_s *r, const char *table_name,
                           const char *fired_by, const char *exceptions);

// --------------------------------------------------------------------------
// reporting - async -> Called by lua on lua.[ch]
//
size_t reporting_connections(redis_sync_s *r);
double reporting_hit_ratio(redis_sync_s *r, const size_t last_x_secs);
size_t reporting_queries_per_sec(redis_sync_s *r, const size_t last_x_secs);

redisReply *reporting_mrange(redis_sync_s *r, const size_t last_x_secs,
                             const size_t n, const char *aggregation,
                             const char *reduce, const char *groupby,
                             const char *filter, ...);
redisReply *reporting_fingerprint_info(redis_sync_s *r,
                                       const char   *fingerprint);
redisReply *reporting_queries_in_fingerprint(redis_sync_s *r,
                                             const char   *fingerprint);
redisReply *reporting_query_info(redis_sync_s *r, const char *key_query);

//--------------------- graphs -> dasboard
// group by hit_or_miss filter by request
#define reporting_hit_and_miss(r, last_x_secs, n)                        \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "hit_or_miss", \
                         "type=request")
// group by ip filter by requests
#define reporting_by_ips(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "ip", "type=request")

// group by sql filter by requests
#define reporting_by_sql(r, last_x_secs, n) \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "sql", "type=request")

// group by cache action filter by cache action
#define reporting_cache_actions(r, last_x_secs, n)                  \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "action", \
                         "type=cache")

//--------------------- lists -> queries reports
#define reporting_misses_by_fingerprints(r, last_x_secs, n)              \
        reporting_mrange(r, last_x_secs, n, "sum", "sum", "fingerprint", \
                         "type=request hit_or_miss=miss")

#define reporting_hits_by_fingerprints(r, last_x_secs, n)                \
        reporting_mrange(r, last_x_secs, n, "sum", "sum", "fingerprint", \
                         "type=request hit_or_miss=hit")

#define reporting_cached_by_fingerprints(r, last_x_secs, n)              \
        reporting_mrange(r, last_x_secs, n, "sum", "sum", "fingerprint", \
                         "type=cache action=cached")

#define reporting_cleans_by_fingerprints(r, last_x_secs, n)              \
        reporting_mrange(r, last_x_secs, n, "sum", "sum", "fingerprint", \
                         "type=cache action=clean")


//--------------------- query info
#define reporting_hit_and_miss_for_fingerprint(r, last_x_secs, n, fingerprint) \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "hit_or_miss",       \
                         "type=request fingerprint=%s", fingerprint)

#define reporting_by_ips_for_fingerprint(r, last_x_secs, n, fingerprint) \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "ip",          \
                         "type=request fingerprint=%s", fingerprint)

#define reporting_cache_actions_for_fingerprint(r, last_x_secs, n,  \
                                                fingerprint)        \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "action", \
                         "type=cache fingerprint=%s", fingerprint)

#define reporting_cleans_by_fingerprint(r, last_x_secs, n, fired_by)     \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "fingerprint", \
                         "type=cache action=clean fired_by=%s", fired_by)

#define reporting_fingerprint_cleans_by_fingerprint(r, last_x_secs, n, \
                                                    fingerprint)       \
        reporting_mrange(r, last_x_secs, n, "avg", "sum", "fired_by",  \
                         "type=cache action=clean fingerprint=%s",     \
                         fingerprint)

#define reporting_timing_for_fingerprint(r, last_x_secs, n, fingerprint) \
        reporting_mrange(r, last_x_secs, n, "avg", "avg", "hit_or_miss", \
                         "type=timing fingerprint=%s", fingerprint)
