// #define DEBUG_HERE

#include <time.h>

#include "dbg.h"
#include "dstrings.h"
#include "generics.h"
#include "lua.h"
#include "macros.h"
#include "memory.h"
#include "query.h"
#include "redis.h"
#include "redis_defs.h"

#include <adapters/libevent.h>

#ifndef DEBUG_HERE
#define redis_cb NULL
#else
#define redis_cb redis_default_cb
#endif

#define ONE_MINUTE ((size_t)60)
#define ONE_HOUR (60 * ONE_MINUTE)
#define ONE_DAY (24 * ONE_HOUR)

typedef struct redis_session {
        redis_s *r;
        query_s *qi;
        char     key[KEY_MAX_SIZE];
} redis_session_s;

static redis_session_s *_alloc_redis_session(redis_s *r);
static void             _free_redis_session(redis_session_s *rs);

typedef struct clean_ctx {
        char  *fired_by;
        char  *exceptions;
        size_t pending;
} clean_ctx_s;

static clean_ctx_s *_alloc_clean_ctx(const char *fired_by,
                                     const char *exceptions);
static void         _free_clean_ctx(clean_ctx_s *ctx);

static void _connect_cb(const redisAsyncContext *c, int status);
static void _disconnect_cb(const redisAsyncContext *c, int status);
static void _check_auth_cb(redisAsyncContext *c, void *r, void *privdata);
static void _free_redis_cb(redisAsyncContext *c, void *r, void *data);
static void _free_redis_session_cb(redisAsyncContext *c, void *reply, void *d);
static void _store_fingerprint_cb(redisAsyncContext *c, void *redis_reply,
                                  void *d);
static void _clean_queries_cb(redisAsyncContext *c, void *reply, void *d);
static void _clean_fingerprints_cb(redisAsyncContext *c, void *reply, void *d);

static void _monitor_cleaned(redisAsyncContext *c, const char *key_fingerprint,
                             const char *fired_by, const int n_queries);
// -----------------------------------------------------------------------------
// Generic Redis functions
// -----------------------------------------------------------------------------
/**
 * It creates a redis_s struct and a synchronous connection to redis
 */
redis_s *redis_alloc(const conf_redis_s *cfg)
{
        redis_s *r   = 0;
        int      ret = 0;
        error_if(cfg == NULL, error, DBC_ERR_NOMEM);

        r = ALLOC_INIT(redis_s, { .key_prefix = cfg->key_prefix });
        error_if(!r, error, DBC_ERR_NOMEM);

        struct timeval timeout = { cfg->connect_timeout, 0 };
        r->sc = redisConnectWithTimeout(cfg->host, cfg->port, timeout);
        error_if(r->sc == NULL, error, "Error connecting to redis");

        ret = redisSetTcpUserTimeout(r->sc, cfg->net_readwrite_timeout);
        warn_if(ret == REDIS_ERR, "Cannot set readwrite timeout %s",
                r->sc->errstr);

        ret = redisEnableKeepAlive(r->sc);
        warn_if(ret == REDIS_ERR, "Cannot set redis socket keetAlive: %s",
                r->sc->errstr);

        if (cfg->password != NULL && strlen(cfg->password) > 0) {
                char       *username = cfg->username == NULL ? "default" :
                                                               cfg->username;
                redisReply *reply = redisCommand(r->sc, "auth %s %s", username,
                                                 cfg->password);
                error_if(reply == NULL && reply->type == REDIS_REPLY_ERROR,
                         error, "Error connecting to redis: %s", reply->str);
                freeReplyObject(reply);
        }
        return r;

error:
        redis_free(r);
        return NULL;
}

/**
 * It creates a redis_s struct and a asynchronous connection to redis
 */
redis_s *redis_async_alloc(const conf_redis_s *cfg, struct event_base *base)
{
        redis_s *r = 0;
        error_if(cfg == NULL, error, DBC_ERR_NOMEM);
        error_if(base == NULL, error, DBC_ERR_NOMEM);

        r = ALLOC_INIT(redis_s, { .key_prefix = cfg->key_prefix });
        error_if(!r, error, DBC_ERR_NOMEM);

        redisOptions options = { 0 };
        REDIS_OPTIONS_SET_TCP(&options, cfg->host, cfg->port);

        struct timeval timeout  = { cfg->connect_timeout, 0 };
        options.connect_timeout = &timeout;

        r->ac = redisAsyncConnectWithOptions(&options);
        if (r->ac->err) {
                /* Let *c leak for now... */
                error("Error: %s\n", r->ac->errstr);
                return NULL;
        }

        redisLibeventAttach(r->ac, base);
        redisAsyncSetConnectCallback(r->ac, _connect_cb);
        redisAsyncSetDisconnectCallback(r->ac, _disconnect_cb);

        if (cfg->password != NULL && strlen(cfg->password) > 0) {
                char *username = cfg->username == NULL ? "default" :
                                                         cfg->username;
                redisAsyncCommand(r->ac, _check_auth_cb, (void *)cfg,
                                  "auth %s %s", username, cfg->password);
        }

        return r;

error:
        redis_free(r);
        return NULL;
}

void redis_async_free(redis_s *r)
{
        redisAsyncCommand(r->ac, _free_redis_cb, (void *)r, "ping");
}

/**
 * Disconect the sync and async redis connection and frees the redis_s struct
 */
void redis_free(redis_s *r)
{
        if (r->ac) redisAsyncFree(r->ac);
        if (r->sc) redisFree(r->sc);

        ALLOC_FREE(r);
}

/**
 * Redis default callback to async write calls to redis
 */
void redis_default_cb(redisAsyncContext *c, void *reply, void *data)
{
        redisReply *r   = reply;
        char       *msg = data;

        if (r == NULL) {
                warn("reply == NULL -> '%s' for: '%s' ",
                     c->errstr ? c->errstr : "Unknown error", msg);
        } else if (r->type == REDIS_REPLY_ERROR) {
                warn("r->type error -> '%s' for '%s'", r->str, msg);
        }

        return;
}

void redis_trace_reply(redisReply *reply, int indent)
{
        if (!reply) {
                trace("%*s[NULL reply]", indent, "");
                return;
        }
        switch (reply->type) {
        case REDIS_REPLY_STRING:
                trace("%*sSTRING: %s", indent, "", reply->str);
                break;
        case REDIS_REPLY_ARRAY:
                trace("%*sARRAY (%zu elements):", indent, "", reply->elements);
                for (size_t i = 0; i < reply->elements; ++i) {
                        redis_trace_reply(reply->element[i], indent + 1);
                }
                break;
        case REDIS_REPLY_INTEGER:
                trace("%*sINTEGER: %lld", indent, "", reply->integer);
                break;
        case REDIS_REPLY_NIL:
                trace("%*sNIL", indent, "");
                break;
        case REDIS_REPLY_STATUS:
                trace("%*sSTATUS: %s", indent, "", reply->str);
                break;
        case REDIS_REPLY_ERROR:
                trace("%*sERROR: %s", indent, "", reply->str);
                break;
        default:
                trace("%*sUNKNOWN TYPE: %d", indent, "", reply->type);
        }
}

// -----------------------------------------------------------------------------
// Monitoring functions
// -----------------------------------------------------------------------------
/**
 * creates or add data to the followinf timeseries:
 *  - KEY_LIVE_FINGERPRINT -> caching hit or miss
 *  - KEY_LIVE_TIME_FINGERPRINT -> query time
 */
void monitor_trace(redis_s *r, const query_s *qi, const bool is_hit,
                   const double duration, const char *ip_addr)
{
        error_if(r == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        const char *hit_or_miss = is_hit ? "hit" : "miss";
        size_t      now_in_ms   = time(NULL) * 1000L;

        char key_fingerprint[KEY_MAX_SIZE];
        char key_metric[KEY_MAX_SIZE];

        KEY_FINGERPRINT(key_fingerprint, r->key_prefix, qi->fingerprint);
        KEY_LIVE_FINGERPRINT(key_metric, key_fingerprint, hit_or_miss, ip_addr);

        REDIS_ASYNC_RUNCHECK(
                r->ac, redis_cb, NULL,
                "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM LABELS db %s "
                "type request hit_or_miss %s fingerprint %s sql %s ip %s",
                key_metric, now_in_ms, ONE_DAY * 1000L, r->key_prefix,
                hit_or_miss, qi->fingerprint, query_type_str(qi->type),
                ip_addr);

        /* // Do not store 0 or near 0 times... */
        KEY_LIVE_TIME_FINGERPRINT(key_metric, key_fingerprint, ip_addr);
        REDIS_ASYNC_RUNCHECK(
                r->ac, redis_cb, NULL,
                "TS.ADD %s %ld %f RETENTION %ld DUPLICATE_POLICY MAX "
                "LABELS db %s type timing hit_or_miss %s fingerprint %s "
                "sql %s ip %s",
                key_metric, now_in_ms, duration, ONE_DAY * 1000L, r->key_prefix,
                hit_or_miss, qi->fingerprint, query_type_str(qi->type),
                ip_addr);

error:
        return;
}

/**
 * Stores a query was cached on the key:
 * - KEY_FINGERPRINT_QUERIES_CACHED
 */
void monitor_cached(redis_s *r, const char *fingerprint)
{
        size_t now_in_ms = time(NULL) * 1000L;

        error_if(!r, error, DBC_ERR_NULL_PTR);
        error_if(!fingerprint, error, DBC_ERR_NULL_PTR);

        char key_fingerprint[KEY_MAX_SIZE];
        char key_metric[KEY_MAX_SIZE];

        KEY_FINGERPRINT(key_fingerprint, r->key_prefix, fingerprint);
        KEY_FINGERPRINT_QUERIES_CACHED(key_metric, key_fingerprint);

        REDIS_ASYNC_RUNCHECK(
                r->ac, redis_cb, NULL,
                "TS.ADD %s %ld 1 RETENTION %ld DUPLICATE_POLICY SUM "
                "LABELS db %s type cache action cached fingerprint %s",
                key_metric, now_in_ms, ONE_DAY * 1000L, r->key_prefix,
                fingerprint);

error:
        return;
}

/**
 * Add a new conneection to the counter
 * - KEY_CONNECTIONS_COUNTER
 */
void monitor_connection_opened(redis_s *r, const char *ip_addr)
{
        char key[KEY_MAX_SIZE];

        KEY_CONNECTIONS_COUNTER(key, r->key_prefix);
        REDIS_ASYNC_RUNCHECK(r->ac, redis_cb, NULL, "INCRBY %s 1", key);

        KEY_CONNECTION_IPS(key, r->key_prefix);
        REDIS_ASYNC_RUNCHECK(r->ac, redis_cb, NULL, "SADD %s %s", key, ip_addr);
}

/**
 * decrease a conneection from the counter
 * - KEY_CONNECTIONS_COUNTER
 */
void monitor_connection_closed(redis_s *r, const char *ip_addr)
{
        char key[KEY_MAX_SIZE];

        KEY_CONNECTIONS_COUNTER(key, r->key_prefix);
        REDIS_ASYNC_RUNCHECK(r->ac, redis_cb, NULL, "INCRBY %s -1", key);

        KEY_CONNECTION_IPS(key, r->key_prefix);
        REDIS_ASYNC_RUNCHECK(r->ac, redis_cb, NULL, "SREM %s %s", key, ip_addr);
}

// -----------------------------------------------------------------------------
// Cache functions
// -----------------------------------------------------------------------------

/**
 * Load query cached data from redis. It returns only the "binary" data of the
 * query in a valid already created dynamic_string_array_s struct.
 *
 * The callback is responsible of freeing the data passed in data
 */
void cache_load(redis_s *r, const query_s *qi, redisCallbackFn *cb, void *data)
{
        char key_fingerprint[KEY_MAX_SIZE];
        char key_query[KEY_MAX_SIZE];
        KEY_FINGERPRINT(key_fingerprint, r->key_prefix, qi->fingerprint);
        KEY_QUERY(key_query, key_fingerprint, qi->key);
        REDIS_ASYNC_RUNCHECK(r->ac, cb, data, "HGET %s cache_data", key_query);
}

// ============================================================
// Cache methods
/**
* stores a new query in the cache. we fills the following:
* - KEY_QUERY
* - KEY_QUERIES_IN_FINGERPRINT
* then is frees the session
*/
void cache_store_query(redis_s *r, const query_s *qi,
                       const dynamic_string_s *stream,
                       const double duration_millis, const size_t ttl)
{
        error_if(r == NULL, error, DBC_ERR_NULL_PTR);
        error_if(r->ac == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);
        error_if(stream == NULL, error, DBC_ERR_NULL_PTR);

        error_if(ds_len(stream) <= 0, error, "cached data is empty");

        char key_fingerprint[KEY_MAX_SIZE];
        char key_query[KEY_MAX_SIZE];

        KEY_FINGERPRINT(key_fingerprint, r->key_prefix, qi->fingerprint);
        KEY_QUERY(key_query, key_fingerprint, qi->key);

        debug("[REDIS] HSET %s fingerprint %s duration %f sql %20s... cache_data "
              "(binary data)",
              key_query, key_fingerprint, duration_millis, qi->query);
        redisAsyncCommand(
                r->ac, redis_cb, NULL,
                "HSET %s fingerprint %s duration %f sql %s cache_data %b",
                key_query, key_fingerprint, duration_millis, qi->query,
                ds_str(stream), ds_len(stream));

        if (ttl > 0) {
                REDIS_ASYNC_RUNCHECK(r->ac, redis_cb, NULL, "EXPIRE %s %ld",
                                     key_query, ttl);
        }

        // Add query to list of query type
        char key_queries_in_fingerprint[KEY_MAX_SIZE];
        KEY_QUERIES_IN_FINGERPRINT(key_queries_in_fingerprint, key_fingerprint);
        REDIS_ASYNC_RUNCHECK(r->ac, redis_cb, NULL, "SADD %s %s",
                             key_queries_in_fingerprint, key_query);

error:
        return;
}

/**
* stores a fingerprint if it doesn't exist. So, we call exsits first and save
* on the callback
*/
void cache_store_fingerprint(redis_s *r, const query_s *qi)
{
        error_if(r == NULL, error, DBC_ERR_NULL_PTR);
        error_if(r->ac == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        redis_session_s *sess = _alloc_redis_session(r);
        sess->qi              = query_copy(qi);

        KEY_FINGERPRINT(sess->key, r->key_prefix, qi->fingerprint);
        REDIS_ASYNC_RUNCHECK(r->ac, _store_fingerprint_cb, sess, "EXISTS %s",
                             sess->key);

error:
        return;
}

/**
 * get the list of fingerprints that uses the tablee table_name. Then in the
 * callback, get the list of queries of each fingerprint, delete all and
 * register in the timeseries the number of queries for fingerprint.
 * clean the session when finish by calling ping
 *
 * exceptions is a string with the fingerprint to not be cleaned
 */

void cache_clean_for_table(redis_s *r, const char *table_name,
                           const char *fired_by, const char *exceptions)
{
        clean_ctx_s *ctx = 0;

        error_if(r == NULL, error, DBC_ERR_NULL_PTR);
        error_if(r->ac == NULL, error, DBC_ERR_NULL_PTR);
        error_if(table_name == NULL, error, DBC_ERR_NULL_PTR);
        error_if(fired_by == NULL, error, DBC_ERR_NULL_PTR);
        error_if(exceptions == NULL, error, DBC_ERR_NULL_PTR);

        ctx = _alloc_clean_ctx(fired_by, exceptions);
        error_if(!ctx, error, DBC_ERR_NOMEM);

        // Get fingerprints in table
        char key_fingerprints_in_table[KEY_MAX_SIZE];
        KEY_FINGERPRINTS_IN_TABLE(key_fingerprints_in_table, r->key_prefix,
                                  table_name);
        REDIS_ASYNC_RUNCHECK(r->ac, _clean_fingerprints_cb, ctx, "SMEMBERS %s",
                             key_fingerprints_in_table);

        return;

error:
        if (ctx) ALLOC_FREE(ctx);
        return;
}

// NOTE: Los fingerprints y su "info" no la borro, así que habrá que pasar un
// limpiador cada X tiempo

// ---------------------------------------------------------------------
// Reporting
// ---------------------------------------------------------------------
size_t reporting_connections(redis_s *r)
{
        size_t conns = 0;
        char   key[KEY_MAX_SIZE];
        KEY_CONNECTIONS_COUNTER(key, r->key_prefix);

        redisReply *reply = 0;
        REDIS_RUNCHECK(reply, r->sc, "GET %s", key);
        if (reply->str) {
                conns = atoi(reply->str);
        }
        freeReplyObject(reply);
        return conns;

error:
        if (reply) freeReplyObject(reply);
        return conns;
}

#define _calculate_time_params(last_x_secs, n, agg_time, from, to) \
        time(&to);                                                 \
        from = to - last_x_secs;                                   \
        from *= 1000;                                              \
        to *= 1000;                                                \
        agg_time = (to - from) / n

double reporting_hit_ratio(redis_s *r, const size_t last_x_secs)
{
        redisReply *reply = 0;

        char *agg    = "max";
        char *reduce = "sum";

        time_t agg_time, from, to;
        _calculate_time_params(last_x_secs, 1, agg_time, from, to);

        // REDIS_RUNCHECK(
        //         reply, r->sc,
        //         "ts.mrange %ld %ld COUNT 1 AGGREGATION %s %ld FILTER db=%s type=request GROUPBY hit_or_miss REDUCE %s",
        //         from, to, agg, agg_time, r->key_prefix, reduce);
        REDIS_RUNCHECK(
                reply, r->sc,
                "ts.mrange %ld + COUNT 1 AGGREGATION %s %ld FILTER db=%s type=request GROUPBY hit_or_miss REDUCE %s",
                from, agg, agg_time, r->key_prefix, reduce);
        // 0 ARRAY (2 elements):
        //  0 ARRAY (3 elements):
        //   0 STRING: hit_or_miss=hit
        //   1 ARRAY (0 elements):
        //   2 ARRAY (1 elements):
        //    ARRAY (2 elements):
        //   0  INTEGER: 1747660800000
        //   1  STATUS: 2929
        //  1 ARRAY (3 elements):
        //   STRING: hit_or_miss=miss
        //   ARRAY (0 elements):
        //   ARRAY (1 elements):
        //    ARRAY (2 elements):
        //     INTEGER: 1747660800000
        //     STATUS: 4370
#ifdef DEBUG_HERE
        redis_trace_reply(reply, 0);
#endif
        error_if(reply->elements == 0, error, "empty reply for timeseries...");

        double hit  = 0;
        double miss = 0;
        for (int i = 0; i < 2; i++) {
                if (reply->element[i]->element[2]->elements == 0) {
                        break;
                }
                debug("%s", reply->element[i]->element[0]->str);
                debug("Elements: %s",
                      reply->element[i]->element[2]->element[0]->element[1]->str);
                if (strstr(reply->element[i]->element[0]->str, "=hit") != NULL)
                {
                        hit = atof(reply->element[i]
                                           ->element[2]
                                           ->element[0]
                                           ->element[1]
                                           ->str);
                } else {
                        miss = atof(reply->element[i]
                                            ->element[2]
                                            ->element[0]
                                            ->element[1]
                                            ->str);
                }
        }
        freeReplyObject(reply);

        debug("hit: %7.2f miss: %7.2f", hit, miss);
        double ret = (hit + miss);

        ret = (ret == 0) ? 0.0 : hit / ret;

        return ret;

error:
        if (reply) freeReplyObject(reply);
        return 0.0;
}

size_t reporting_queries_per_sec(redis_s *r, const size_t last_x_secs)
{
        redisReply *reply = 0;
        double      ret   = 0.0;

        char *agg    = "avg";
        char *reduce = "sum";

        time_t agg_time, from, to;
        _calculate_time_params(last_x_secs, 1, agg_time, from, to);

        // REDIS_RUNCHECK(
        //         reply, r->sc,
        //         "ts.mrange %ld %ld COUNT 1 AGGREGATION %s %ld FILTER db=%s type=request GROUPBY db REDUCE %s",
        //         from, to, agg, agg_time, r->key_prefix, reduce);
        REDIS_RUNCHECK(
                reply, r->sc,
                "ts.mrange %ld + COUNT 1 AGGREGATION %s %ld FILTER db=%s type=request GROUPBY db REDUCE %s",
                from, agg, agg_time, r->key_prefix, reduce);
        // ARRAY (1 elements):                                                                                                                                                │
        //   ARRAY (3 elements):                                                                                                                                              │
        //     STRING: db=dbc:pgsql                                                                                                                                           │
        //     ARRAY (0 elements):                                                                                                                                            │
        //     ARRAY (1 elements):                                                                                                                                            │
        //       ARRAY (2 elements):                                                                                                                                          │
        //         INTEGER: 1747653900000                                                                                                                                     │
        //         STATUS: 200.7986577181208
#ifdef DEBUG_HERE
        redis_trace_reply(reply, 0);
#endif
        if (reply->elements == 0 ||
            reply->element[0]->element[2]->elements == 0)
        {
                debug("empty reply for timeseries...");
                goto nodata;
        }

        if (reply->element[0]->element[2]->element[0]->elements > 1) {
                ret = atof(reply->element[0]
                                   ->element[2]
                                   ->element[0]
                                   ->element[1]
                                   ->str);
        }

        freeReplyObject(reply);
        return ret;

nodata:
error:
        if (reply) freeReplyObject(reply);
        return 0;
}

redisReply *reporting_mrange(redis_s *r, const size_t last_x_secs,
                             const size_t n, const char *aggregation,
                             const char *reduce, const char *filter,
                             const char *groupby)
{
        redisReply *reply = 0;
        error_if(!r, error, DBC_ERR_NULL_PTR);

        time_t agg_time, from, to;
        _calculate_time_params(last_x_secs, n, agg_time, from, to);
        // ts.mrange - + AGGREGATION avg 30000 FILTER type=request sql=select GROUPBY hit_or_miss REDUCE sum
        // REDIS_RUNCHECK(
        //         reply, r->sc,
        //         "ts.mrange %ld %ld AGGREGATION %s %ld count %ld FILTER db=%s %s GROUPBY %s REDUCE %s",
        //         from, to, agg, agg_time, n, r->key_prefix, filter, groupby,
        //         reduce);
        REDIS_RUNCHECK(
                reply, r->sc,
                "ts.mrange %ld + AGGREGATION %s %ld count %ld FILTER db=%s %s GROUPBY %s REDUCE %s",
                from, aggregation, agg_time, n, r->key_prefix, filter, groupby,
                reduce);
        warn_if(reply->elements == 0, "empty reply for timeseries...");

#ifdef DEBUG_HERE
        redis_trace_reply(reply, 0);
#endif

        return reply;

error:
        if (reply) freeReplyObject(reply);
        return NULL;
}

// --------------------------------------------------------------------
// Helper functions
// --------------------------------------------------------------------
static void _free_redis_session(redis_session_s *rs)
{
        error_if(!rs, error, DBC_ERR_NULL_PTR);

        query_free(rs->qi);
        ALLOC_FREE(rs);

error:
        return;
}

static redis_session_s *_alloc_redis_session(redis_s *r)
{
        redis_session_s *rs = 0;
        error_if(!r, error, DBC_ERR_NULL_PTR);

        rs = ALLOC_INIT(redis_session_s, { .r = r });
        error_if(!rs, error, DBC_ERR_NOMEM);

        return rs;

error:
        _free_redis_session(rs);
        return NULL;
}

/**
 * callback for an async redis connection. it checks if the connection was
 * succesful
 */
static void _connect_cb(const redisAsyncContext *c, int status)
{
        if (status != REDIS_OK) {
                error("Cannot connect...: %s", c->errstr);
                return;
        }
        debug("Connected to redis...");
}

/**
 * callback for an async redis disconnection. it checks if the disconnection
 * was succesful
 */
static void _disconnect_cb(const redisAsyncContext *c, int status)
{
        if (status != REDIS_OK) {
                error("disconnectng from redis...: %s", c->errstr);
                return;
        }
        debug("Disconnected fron redis...");
}

/**
 * If the connection to redis is authenticated this callback is called after
 * the redis auth command
 */
static void _check_auth_cb(redisAsyncContext *c, void *r, void *privdata)
{
        UNUSED(privdata);

        redisReply *reply = r;
        error_if(!reply, error, "error doing redis auth: %s", c->errstr);
        error_if(reply->type == REDIS_REPLY_ERROR, error,
                 "error conecting with user pass...");

        debug("redis authentication Ok!");

error:
        return;
}

static void _free_redis_cb(redisAsyncContext *c, void *r, void *data)
{
        redisReply *reply = r;
        if (reply == NULL) {
                if (c->errstr) {
                        warn("errstr: %s\n", c->errstr);
                }
                return;
        }
        redisAsyncDisconnect(c);
        redis_free(data);
}

/**
 * Stores queries cleaned
 * - KEY_FINGERPRINT_QUERIES_CLEANED
 */
static void _monitor_cleaned(redisAsyncContext *c, const char *key_fingerprint,
                             const char *fired_by, const int n_queries)
{
        error_if(c == NULL, error, DBC_ERR_NULL_PTR);
        error_if(key_fingerprint == NULL, error, DBC_ERR_NULL_PTR);
        error_if(n_queries < 1, error, DBC_ERR_NULL_PTR);

        size_t key_fingerprint_len = strlen(key_fingerprint);

        char fingerprint[KEY_MAX_SIZE];
        FINGERPRINT_FROM_KEY_FINGERPRINT(fingerprint, key_fingerprint,
                                         key_fingerprint_len);

        char key_prefix[KEY_MAX_SIZE];
        KEY_PREFIX_FROM_KEY_FINGERPRINT(key_prefix, key_fingerprint,
                                        key_fingerprint_len);

        char   key_metric[KEY_MAX_SIZE];
        size_t now_in_ms = time(NULL) * 1000L;
        KEY_FINGERPRINT_QUERIES_CLEANED(key_metric, key_fingerprint, fired_by);
        REDIS_ASYNC_RUNCHECK(
                c, redis_cb, NULL,
                "TS.ADD %s %ld %d RETENTION %ld DUPLICATE_POLICY SUM "
                "LABELS db %s type cache action clean fingerprint %s fired_by %s",
                key_metric, now_in_ms, n_queries, ONE_DAY * 1000L, key_prefix,
                fingerprint, fired_by);

error:
        return;
}

// Helper functions
// -----------------------------------------------------------------
static void _free_redis_session_cb(redisAsyncContext *c, void *reply, void *d)
{
        UNUSED(c);
        UNUSED(reply);

        if (!d) return;

        _free_redis_session(d);
}

static void _store_fingerprint_cb(redisAsyncContext *c, void *redis_reply,
                                  void *d)
{
        redis_session_s *rs = 0;
        error_if(!c, error, DBC_ERR_NULL_PTR);
        error_if(!d, error, DBC_ERR_NULL_PTR);
        // error_if(!redis_reply, error, DBC_ERR_NULL_PTR);

        rs = d;

        redisReply *reply = redis_reply;
        if (!reply) {
                const char *msg = c->errstr ? c->errstr : "Unknown error";
                warn("redis error while store fingerprint: %s", msg);
                goto error;

        } else if (reply->integer == 1) {
                // key exists -> return
                debug("fingerprint '%s' already exists so do not store",
                      rs->qi->fingerprint);
                goto error;
        }
        char *key_fingerprint = rs->key;
        REDIS_ASYNC_RUNCHECK(c, redis_cb, NULL, "HSET %s type %s sql %s",
                             key_fingerprint, query_type_str(rs->qi->type),
                             rs->qi->normalized);

        char key_fingerprints_in_type[KEY_MAX_SIZE];
        KEY_FINGERPRINTS_IN_TYPE(key_fingerprints_in_type, rs->r->key_prefix,
                                 query_type_str(rs->qi->type));
        REDIS_ASYNC_RUNCHECK(c, redis_cb, NULL, "SADD %s %s",
                             key_fingerprints_in_type, key_fingerprint);

        char key_fingerprints_in_table[KEY_MAX_SIZE];
        char key_tables_list[KEY_MAX_SIZE];
        char key_tables_in_fingerprint[KEY_MAX_SIZE];

        ssize_t     i = 0;
        const char *s = 0;
        if (dsa_len(rs->qi->tables) > 0) {
                // adding query_type and query to tables lists
                for (i = 0; i < dsa_len(rs->qi->tables); i++) {
                        s = dsa_string_get(rs->qi->tables, i);
                        KEY_FINGERPRINTS_IN_TABLE(key_fingerprints_in_table,
                                                  rs->r->key_prefix, s);
                        REDIS_ASYNC_RUNCHECK(c, redis_cb, NULL, "SADD %s %s",
                                             key_fingerprints_in_table,
                                             key_fingerprint);

                        KEY_TABLES_LIST(key_tables_list, rs->r->key_prefix);
                        REDIS_ASYNC_RUNCHECK(c, redis_cb, NULL, "SADD %s %s",
                                             key_tables_list, s);

                        KEY_TABLES_IN_FINGERPRINT(key_tables_in_fingerprint,
                                                  key_fingerprint);
                        REDIS_ASYNC_RUNCHECK(c, redis_cb, NULL, "SADD %s %s",
                                             key_tables_in_fingerprint, s);
                }
        }

        REDIS_ASYNC_RUNCHECK(c, _free_redis_session_cb, rs, "%s", "PING");

        return;

error:
        _free_redis_session(rs);
        return;
}

static void _del_query_cb(redisAsyncContext *c, void *reply, void *data)
{
        UNUSED(c);
        UNUSED(reply);

        error_if(!data, error, DBC_ERR_NULL_PTR);

        clean_ctx_s *ctx = data;

        ctx->pending--;
        if (ctx->pending == 0) {
                _free_clean_ctx(ctx);
        }

error:
        return;
}

static void _clean_queries_cb(redisAsyncContext *c, void *reply, void *data)
{
        redisReply  *r   = reply;
        clean_ctx_s *ctx = data;

        ctx->pending--;

        error_if(!c, error, DBC_ERR_NULL_PTR);
        error_if(!reply, error, DBC_ERR_NULL_PTR);
        error_if(!data, error, DBC_ERR_NULL_PTR);

        if (r->elements == 0) {
                debug("No queries for fingerprint");
                goto check_pending;
        }

        for (size_t i = 0; i < r->elements; i++) {
                ctx->pending++;
                REDIS_ASYNC_RUNCHECK(c, _del_query_cb, ctx, "DEL %s",
                                     r->element[i]->str);
        }

        char key_fingerprint[KEY_MAX_SIZE];
        KEY_FINGERPRINT_FROM_QUERY_KEY(key_fingerprint, r->element[0]->str,
                                       r->element[0]->len);
        _monitor_cleaned(c, key_fingerprint, ctx->fired_by, r->elements);

check_pending:
        if (ctx->pending == 0) {
                _free_clean_ctx(ctx);
        }

error:
        return;
}

static void _clean_fingerprints_cb(redisAsyncContext *c, void *reply,
                                   void *data)
{
        redisReply  *r   = reply;
        clean_ctx_s *ctx = data;

        if (r == NULL || r->type != REDIS_REPLY_ARRAY) {
                const char *msg = c->errstr ? c->errstr : "Unknown error";
                warn("cleanning fingerprint: %s", msg);
                if (ctx->pending == 0) {
                        _free_clean_ctx(ctx);
                }
        }

        // if (r->elements == 0) {
        //         // debug("No fingerprints for table %s",
        //         //       cache->key_fingerprints_in_table);
        //         _free_clean_ctx(ctx);
        // }

        char key_queries_in_fingerprint[KEY_MAX_SIZE];
        for (size_t i = 0; i < r->elements; i++) {
                // check if the fingerpint is in the list of fingerprint exceptions
                if (strstr(ctx->exceptions, r->element[i]->str)) continue;

                ctx->pending++;
                KEY_QUERIES_IN_FINGERPRINT(key_queries_in_fingerprint,
                                           r->element[i]->str);
                REDIS_ASYNC_RUNCHECK(c, _clean_queries_cb, ctx, "SMEMBERS %s",
                                     key_queries_in_fingerprint);

                REDIS_ASYNC_RUNCHECK(c, redis_cb, NULL, "DEL %s",
                                     key_queries_in_fingerprint);
        }

        if (ctx->pending == 0) {
                _free_clean_ctx(ctx);
        }
}

static clean_ctx_s *_alloc_clean_ctx(const char *fired_by,
                                     const char *exceptions)
{
        debug("creating clean_ctx - fired_by: '%s' exceptions: '%s'", fired_by,
              exceptions);
        clean_ctx_s *ctx =
                ALLOC_INIT(clean_ctx_s, { .fired_by   = strdup(fired_by),
                                          .exceptions = strdup(exceptions),
                                          .pending    = 0

                                        });

        return ctx;
}

static void _free_clean_ctx(clean_ctx_s *ctx)
{
        if (!ctx) {
                debug("ctx is NULL...");
                return;
        }

        debug("cleaning clean_ctx - fired_by: '%s' exceptions: '%s'",
              ctx->fired_by, ctx->exceptions);

        ALLOC_FREE(ctx->fired_by);
        ALLOC_FREE(ctx->exceptions);
        ALLOC_FREE(ctx);
}
