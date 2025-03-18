#include <time.h>

#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/observability.h>
#include <dbcache/query.h>
#include <dbcache/redis_keys.h>

typedef struct observability {
        redis_instance_s *inst;
        const sds         prefix;

        // define the keys here so we can reuse and delete all at once
        sds key_fingerprint;
        sds key_metric;

} observability_s;

observability_s *observability_new(config_s *cfg, redis_instance_s *inst)
{
        observability_s *obs = 0;

        error_if(cfg == NULL, error, "Config is empty");
        error_if(inst == NULL, error, "redis instance is empty");

        obs = ALLOC_INIT(observability_s,
                         {.inst = inst, .prefix = cfg->redis.key_prefix});
        error_if(obs == NULL, error, "no memory");

        obs->key_fingerprint = sdsempty();
        obs->key_metric      = sdsempty();

        return obs;

error:
        observability_free(obs);
        return NULL;
}

void observability_free(observability_s *obs)
{
        if (!obs) return;

        sdsfree(obs->key_fingerprint);
        sdsfree(obs->key_metric);

        ALLOC_FREE(obs);
}

#define REDIS_RUNCHECK(r, sock, inst, cmd, ...)                                \
        r = redis_command(sock, inst, cmd, __VA_ARGS__);                       \
        warn_if(NULL == r || REDIS_REPLY_ERROR == r->type,                     \
                "'" cmd "': %s",                                               \
                __VA_ARGS__,                                                   \
                redis_errstr(sock))

#define ONE_MINUTE ((size_t)60)
#define ONE_HOUR (60 * ONE_MINUTE)
#define ONE_DAY (24 * ONE_HOUR)

void observability_trace(observability_s    *obs,
                         const query_info_s *qi,
                         bool                is_hit,
                         double              duration)
{
        redisReply     *r    = 0;
        redis_socket_s *sock = 0;

        sock = redis_get_socket(obs->inst);
        error_if(NULL == sock, error, "cannot get redis connection");

        char  *hit_or_miss = is_hit ? "hit" : "miss";
        size_t now_in_ms   = time(NULL) * 1000L;

        KEY_FINGERPRINT(obs->key_fingerprint, obs->prefix, qi->fingerprint);

        KEY_LIVE_FINGERPRINT(
            obs->key_metric, obs->key_fingerprint, hit_or_miss);
        REDIS_RUNCHECK(r,
                       sock,
                       obs->inst,
                       "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM "
                       "LABELS db %s type %s fingerprint %s sql %s db %s",
                       obs->key_metric,
                       now_in_ms,
                       ONE_DAY * 1000L,
                       hit_or_miss,
                       obs->key_fingerprint,
                       obs->prefix,
                       QUERY_TYPE_TO_STRING[qi->type],
                       obs->prefix);
        freeReplyObject(r);

        KEY_LIVE_TIME_FINGERPRINT(obs->key_metric, obs->key_fingerprint);
        REDIS_RUNCHECK(r,
                       sock,
                       obs->inst,
                       "TS.ADD %s %ld %f RETENTION %ld DUPLICATE_POLICY MAX "
                       "LABELS db %s type %s fingerprint %s sql %s",
                       obs->key_metric,
                       now_in_ms,
                       duration,
                       ONE_DAY * 1000L,
                       obs->prefix,
                       hit_or_miss,
                       qi->fingerprint,
                       QUERY_TYPE_TO_STRING[qi->type]);
        freeReplyObject(r);

        redis_release_socket(obs->inst, sock);

        return;

error:
        if (sock) redis_release_socket(obs->inst, sock);
}

void observability_cached_query(observability_s *obs, const query_info_s *qi)
{

        redisReply     *r    = 0;
        redis_socket_s *sock = 0;

        sock = redis_get_socket(obs->inst);
        error_if(NULL == sock, error, "cannot get redis connection");

        size_t now_in_ms = time(NULL) * 1000L;
        KEY_LIVE_ADD_CACHE(obs->key_metric, obs->prefix);
        REDIS_RUNCHECK(
            r,
            sock,
            obs->inst,
            "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM "
            "LABELS db %s type cached_query fingerprint %s statment %s db %s",
            obs->key_metric,
            now_in_ms,
            ONE_DAY * 1000L,
            obs->prefix,
            obs->key_fingerprint,
            QUERY_TYPE_TO_STRING[qi->type],
            obs->prefix);
        freeReplyObject(r);

        KEY_ADDED_QUERY_EV(obs->key_metric, obs->prefix);
        REDIS_RUNCHECK(r,
                       sock,
                       obs->inst,
                       "XADD %s * db %s type %s fingerprint %s query %s",
                       obs->key_metric,
                       obs->prefix,
                       QUERY_TYPE_TO_STRING[qi->type],
                       qi->fingerprint,
                       qi->key);
        freeReplyObject(r);

        redis_release_socket(obs->inst, sock);

        return;

error:
        if (sock) redis_release_socket(obs->inst, sock);
}

void observability_cleaned_by(observability_s *obs,
                              const char      *by,
                              const char      *name,
                              const size_t     n)
{
        redisReply     *r    = 0;
        redis_socket_s *sock = 0;

        sock = redis_get_socket(obs->inst);
        error_if(NULL == sock, error, "cannot get redis connection");

        size_t now_in_ms = time(NULL) * 1000L;
        KEY_LIVE_CLEAN_CACHE(obs->key_metric, obs->prefix);
        REDIS_RUNCHECK(r,
                       sock,
                       obs->inst,
                       "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM "
                       "LABELS db %s type cache_clean by %s name %s",
                       obs->key_metric,
                       now_in_ms,
                       ONE_DAY * 1000L,
                       obs->prefix,
                       by,
                       name);
        freeReplyObject(r);

        KEY_CACHE_DELETED_EV(obs->key_metric, obs->prefix);
        REDIS_RUNCHECK(r,
                       sock,
                       obs->inst,
                       "XADD %s * db %s by %s name %s N %ld",
                       obs->key_metric,
                       obs->prefix,
                       by,
                       name,
                       n);
        freeReplyObject(r);

        redis_release_socket(obs->inst, sock);

        return;

error:
        if (sock) redis_release_socket(obs->inst, sock);
}
