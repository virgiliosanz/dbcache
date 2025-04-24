// #define DEBUG_HERE

#include <hiredis.h>
#include <time.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <common/redis.h>
#include <common/redis_keys.h>

#include <proxy/monitor.h>
#include <proxy/query.h>

typedef struct monitor {
        redisAsyncContext *redis;
        const char        *prefix;

        // define the keys here so we can reuse and delete all at once
        char key_fingerprint[KEY_MAX_SIZE];
        char key_metric[KEY_MAX_SIZE];

} monitor_s;

#ifndef DEBUG_HERE
#define redis_cb NULL
#else
#define redis_cb debug_commands_cb
static void debug_commands_cb(redisAsyncContext *c, void *r, void *d)
{
        (void)d;
        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s", c->errstr);
                return;
        }
        debug("[REDIS ASYC] callback reply: %s", reply->str);
}
#endif

monitor_s *monitor_alloc(const char *prefix, redisAsyncContext *redis)
{
        monitor_s *mon = 0;

        error_if(prefix == NULL, error, DBC_ERR_NULL_PTR);
        error_if(redis == NULL, error, DBC_ERR_NULL_PTR);

        mon = ALLOC_INIT(monitor_s, { .redis = redis, .prefix = prefix });
        error_if(mon == NULL, error, DBC_ERR_NOMEM);

        return mon;

error:
        monitor_free(mon);
        return NULL;
}

void monitor_free(monitor_s *mon)
{
        if (!mon) return;

        ALLOC_FREE(mon);
}

#define ONE_MINUTE ((size_t)60)
#define ONE_HOUR (60 * ONE_MINUTE)
#define ONE_DAY (24 * ONE_HOUR)

void monitor_trace(monitor_s *mon, const query_s *qi, bool is_hit,
                   double duration)
{
        error_if(mon == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        const char *hit_or_miss = is_hit ? "hit" : "miss";
        size_t      now_in_ms   = time(NULL) * 1000L;

        KEY_FINGERPRINT(mon->key_fingerprint, mon->prefix, qi->fingerprint);
        KEY_LIVE_FINGERPRINT(mon->key_metric, mon->key_fingerprint,
                             hit_or_miss);
        debug("is_hit fingerprint: %s live: %s ->  %s", mon->key_fingerprint,
              mon->key_metric, hit_or_miss);

        REDIS_ASYNC_RUNCHECK(
                mon->redis, redis_cb, NULL,
                "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM LABELS db %s "
                "type request hit_or_miss %s fingerprint %s sql %s",
                mon->key_metric, now_in_ms, ONE_DAY * 1000L, mon->prefix,
                hit_or_miss, qi->fingerprint, query_type_str(qi->type));

        /* // Do not store 0 or near 0 times... */
        /* if (duration > 0.0001) { */
        KEY_LIVE_TIME_FINGERPRINT(mon->key_metric, mon->key_fingerprint);
        REDIS_ASYNC_RUNCHECK(
                mon->redis, redis_cb, NULL,
                "TS.ADD %s %ld %f RETENTION %ld DUPLICATE_POLICY MAX "
                "LABELS db %s type timing hit_or_miss %s fingerprint %s "
                "sql %s",
                mon->key_metric, now_in_ms, duration, ONE_DAY * 1000L,
                mon->prefix, hit_or_miss, qi->fingerprint,
                query_type_str(qi->type));
        /* } */

error:
        return;
}

void monitor_cached(monitor_s *mon, const query_s *qi)
{
        size_t now_in_ms = time(NULL) * 1000L;

        error_if(mon == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        KEY_LIVE_ADD_CACHE(mon->key_metric, mon->prefix);
        REDIS_ASYNC_RUNCHECK(
                mon->redis, redis_cb, NULL,
                "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM "
                "LABELS db %s type cached_query fingerprint %s sql %s",
                mon->key_metric, now_in_ms, ONE_DAY * 1000L, mon->prefix,
                qi->fingerprint, query_type_str(qi->type));

        KEY_ADDED_QUERY_EV(mon->key_metric, mon->prefix);
        REDIS_ASYNC_RUNCHECK(
                mon->redis, redis_cb, NULL,
                "XADD %s MAXLEN ~ %d * db %s type %s fingerprint %s query %s",
                mon->key_metric, MAX_STREAMS, mon->prefix,
                query_type_str(qi->type), qi->fingerprint, qi->key);

error:
        return;
}

void monitor_cleaned_by(monitor_s *mon, const char *by, const char *name)
{
        size_t now_in_ms = time(NULL) * 1000L;

        error_if(mon == NULL, error, DBC_ERR_NULL_PTR);
        error_if(by == NULL, error, DBC_ERR_NULL_PTR);
        error_if(name == NULL, error, DBC_ERR_NULL_PTR);

        KEY_LIVE_CLEAN_CACHE(mon->key_metric, mon->prefix);
        REDIS_ASYNC_RUNCHECK(
                mon->redis, redis_cb, NULL,
                "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM "
                "LABELS db %s type cache_clean by %s name %s",
                mon->key_metric, now_in_ms, ONE_DAY * 1000L, mon->prefix, by,
                name);

        KEY_CACHE_DELETED_EV(mon->key_metric, mon->prefix);
        REDIS_ASYNC_RUNCHECK(mon->redis, redis_cb, NULL,
                             "XADD %s MAXLEN ~ %d * db %s by %s name %s",
                             mon->key_metric, MAX_STREAMS, mon->prefix, by,
                             name);

error:
        return;
}

void monitor_connection_opened(monitor_s *mon)
{
        KEY_CONNECTIONS_COUNTER(mon->key_metric, mon->prefix);
        REDIS_ASYNC_RUNCHECK(mon->redis, redis_cb, NULL, "INCR %s",
                             mon->key_metric);
}

void monitor_connection_closed(monitor_s *mon)
{
        KEY_CONNECTIONS_COUNTER(mon->key_metric, mon->prefix);
        REDIS_ASYNC_RUNCHECK(mon->redis, redis_cb, NULL, "INCRBY %s -1",
                             mon->key_metric);
}
