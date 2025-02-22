#include "config.h"
#include <net.h> /* hiredis net.h */
#include <pthread.h>
#include <sds.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/time.h>

#include <core/arrays.h>
#include <core/dbg.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/query.h>

typedef enum direction {
    DIRECTION_UNKNOWN,
    DIRECTION_SERVER,
    DIRECTION_CLIENT
} direction_t;

typedef struct redis_data {
    size_t  n;
    size_t  m;
    char  **streams;
    size_t *strlen;
} redis_data_t;

typedef struct cache {
    redisContext *redis;
    const sds     prefix;

    query_info_t *qi;

    // Request in currrent session
    sds_array_t *streams;

    // Lua Setup
    lua_State             *lua;
    const conf_callback_t *lua_cbs[QUERY_TYPES_N];

    // To store redis data and reutilize it
    redis_data_t rd;
} cache_t;

#define INITIAL_CACHE_DATA_STREAMS (5)

// Helper functions
static void cache_fill_data_from_redis(cache_t *cache, const redisReply *r);
static redisContext *cache_new_redis_context(const conf_redis_t *r);

cache_t *cache_new(const config_t *cfg)
{
    cache_t *cache = 0;

    check(cfg, "Config is empty");

    cache =
        ALLOC_INIT(cache_t, {.prefix = cfg->redis.key_prefix, .lua = cfg->lua});
    check_mem(cache);

    cache->redis = cache_new_redis_context(&cfg->redis);
    check(cache->redis, "cannot connect to redis");

    for (size_t i = 0; i < QUERY_TYPES_N; i++) {
        cache->lua_cbs[i] = &cfg->callbacks[i];
    }

    cache->qi = query_info_alloc();
    check_mem(cache->qi);

    cache->streams = sds_array_alloc(INITIAL_CACHE_DATA_STREAMS);
    check_mem(cache->streams);

    cache->rd.streams = calloc(INITIAL_CACHE_DATA_STREAMS, sizeof(char *));
    check_mem(cache->rd.streams);

    cache->rd.strlen = calloc(INITIAL_CACHE_DATA_STREAMS, sizeof(size_t));
    check_mem(cache->rd.streams);

    cache->rd.m = INITIAL_CACHE_DATA_STREAMS;

    return cache;

error:
    cache_free(cache);
    return NULL;
}

void cache_free(cache_t *cache)
{
    if (!cache) return;

    if (cache->redis) redisFree(cache->redis);
    sdsfree(cache->prefix);

    sds_array_free(cache->streams);

    ALLOC_FREE(cache->rd.streams);
    ALLOC_FREE(cache->rd.strlen);

    ALLOC_FREE(cache);
}

void cache_add_server_request(cache_t     *cache,
                              const char  *stream,
                              const size_t n)
{
    // Just store data for Selects and procedures
    if (cache->qi->type != QT_SELECT || cache->qi->type == QT_PROCEDURE) {
        return;
    }

    cache->streams = sds_array_add_s(cache->streams, stream, n);
}

void cache_new_session(cache_t *cache, sds sql)
{
    sds_array_reset(cache->streams);
    if (!query_parse(cache->qi, sql)) {
        log_warn("Error parsing query: %s", sql);
    }
}

#define MAX_KEY (1024)
#define KEY_TOO_LONG "redis key '%s' is too long"
#define QUERY_KEY(buff, cache, qi)                                             \
    check(snprintf(buff,                                                       \
                   MAX_KEY,                                                    \
                   "{%s:normalized:%s}:query:%s",                              \
                   cache->prefix,                                              \
                   qi->fingerprint,                                            \
                   qi->key) < MAX_KEY,                                         \
          KEY_TOO_LONG,                                                        \
          "query_key")

bool cache_aside(cache_t *cache, struct bufferevent *client_bev)
{
    redisReply *r = 0;
    char        key[MAX_KEY + 1];

    if (cache->qi->type == QT_SELECT || cache->qi->type == QT_PROCEDURE) {
        QUERY_KEY(key, cache, cache->qi);
        debug("============================================================");
        debug("Key: %s SQL: \n%s", key, cache->qi->query);

        r = redisCommand(cache->redis, "HGETALL %s", key);
        check(r, "redis hgetall for '%s': %s", key, cache->redis->errstr);
        check(r->type != REDIS_REPLY_ERROR,
              "redis hgetall error for '%s': %s",
              key,
              cache->redis->errstr);

        if (r->type != REDIS_REPLY_ARRAY) {
            freeReplyObject(r);
            debug("query key '%s' not cached -> no data in redis", key);

            return false;
        }

        // The query is cached
        cache_fill_data_from_redis(cache, r);
        freeReplyObject(r);

        if (cache->rd.n == 0) {
            debug("query key '%s' 0 cached elements -> not cached", key);

            return false;
        }

        debug("query key '%s' cached!!! :-)", key);
        for (size_t i = 0; i < cache->rd.n; i++) {
            bufferevent_write(
                client_bev, cache->rd.streams[i], cache->rd.strlen[i]);
        }
        debug("------------------------------------------------------------");

        return true;
    }

error:
    return false;
}

#define NORMALIZED_KEY(buff, cache, qi)                                        \
    check(snprintf(buff,                                                       \
                   MAX_KEY,                                                    \
                   "{%s:normalized:%s}",                                       \
                   cache->prefix,                                              \
                   qi->fingerprint) < MAX_KEY,                                 \
          KEY_TOO_LONG,                                                        \
          "normalized_key")

#define NORMALIZED_LIST_KEY(buff, cache, qi)                                   \
    check(snprintf(buff,                                                       \
                   MAX_KEY,                                                    \
                   "{%s:normalized:%s}:queries",                               \
                   cache->prefix,                                              \
                   qi->fingerprint) < MAX_KEY,                                 \
          KEY_TOO_LONG,                                                        \
          "normalized_list_key")

#define INFO_TABLE_NORMALIZED_KEY(buff, cache, table)                          \
    check(snprintf(buff,                                                       \
                   MAX_KEY,                                                    \
                   "{%s:info}:table:%s:normalized",                            \
                   cache->prefix,                                              \
                   table) < MAX_KEY,                                           \
          KEY_TOO_LONG,                                                        \
          "table_normalized_key")

#define INFO_TABLE_QUERY_KEY(buff, cache, table)                               \
    check(                                                                     \
        snprintf(                                                              \
            buff, MAX_KEY, "{%s:info}:table:%s:query", cache->prefix, table) < \
            MAX_KEY,                                                           \
        KEY_TOO_LONG,                                                          \
        "table_query_key")

#define INFO_QUERY_LIST_KEY(buff, cache)                                       \
    check(snprintf(buff, MAX_KEY, "{%s:info}:queries", cache->prefix) <        \
              MAX_KEY,                                                         \
          KEY_TOO_LONG,                                                        \
          "info_query_list_key")

#define INFO_TABLE_LIST_KEY(buff, cache)                                       \
    check(snprintf(buff, MAX_KEY, "{%s:info}:tables", cache->prefix) <         \
              MAX_KEY,                                                         \
          KEY_TOO_LONG,                                                        \
          "info_table_list_key")

#define BEGIN_TRANSACTION(cache, redis, r)                                     \
    r = redisCommand(redis, "MULTI");                                          \
    check(r || !redis->err, "starting transaction: %s", redis->errstr);        \
    freeReplyObject(r);

#define EXEC_TRANSACTION(cache, redis, r)                                      \
    r = redisCommand(redis, "EXEC");                                           \
    check(r || !redis->err, "commiting transaction: %s", redis->errstr);       \
    freeReplyObject(r);

void cache_store_query(cache_t *cache, const size_t ttl)
{
    redisReply *r = 0;
    size_t      i = 0;
    sds         s = 0;
    size_t      n = 0;

    char normalized_key[MAX_KEY + 1] = {0};
    char query_key[MAX_KEY + 1]      = {0};
    char key[MAX_KEY + 1]            = {0};

    const query_info_t *qi = cache->qi;

    sds tables = sds_array_join(qi->tables, ",", sds_array_len(qi->tables));
    check(tables, "Error joining the list of tables");

    NORMALIZED_KEY(normalized_key, cache, qi);
    QUERY_KEY(query_key, cache, qi);
    NORMALIZED_LIST_KEY(key, cache, qi);

    // Start process
    BEGIN_TRANSACTION(cache, cache->redis, r);

    // Adding normalized query (it may already exist)
    redisAppendCommand(cache->redis,
                       "HSET %s normalized %s tables %s statement %s",
                       normalized_key,
                       qi->fingerprint,
                       tables,
                       qi->normalized);
    // Add query to list of query type
    redisAppendCommand(cache->redis, "SADD %s %s", key, query_key);
    // Add query to cache
    redisAppendCommand(cache->redis,
                       "HSET %s normalized %s statement %s",
                       query_key,
                       qi->fingerprint,
                       qi->query);

    // Add cache data to key, only save data from server
    for (i = 0; i < sds_array_len(cache->streams); i++) {
        s = sds_array_get(cache->streams, i);
        redisAppendCommand(cache->redis,
                           "HSET %s cache_data_%d %b",
                           query_key,
                           i,
                           s,
                           sdslen(s));
        n++;
    }

    redisAppendCommand(cache->redis, "HSET %s cache_data_n %d", query_key, n);
    if (ttl > 0) {
        redisAppendCommand(cache->redis, "EXPIRE %s %d", query_key, ttl);
    }

    EXEC_TRANSACTION(cache, cache->redis, r);

    // adding query_type and query to tables lists
    // have to be made in twho transactions to avoid cross slots error.
    BEGIN_TRANSACTION(cache, cache->redis, r);
    for (i = 0; i < sds_array_len(qi->tables); i++) {
        s = sds_array_get(qi->tables, i);
        INFO_TABLE_NORMALIZED_KEY(key, cache, s);
        redisAppendCommand(cache->redis, "SADD %s %s", key, normalized_key);

        INFO_TABLE_QUERY_KEY(key, cache, s);
        redisAppendCommand(cache->redis, "SADD %s %s", key, query_key);

        INFO_TABLE_LIST_KEY(key, cache);
        redisAppendCommand(cache->redis, "SADD %s %s", key, s);
    }

    INFO_QUERY_LIST_KEY(key, cache);
    redisAppendCommand(cache->redis, "SADD %s %s", key, normalized_key);

    EXEC_TRANSACTION(cache, cache->redis, r);

    sdsfree(tables);
    debug("all keys are saved.... this is called from LUA");
    return;

error:
    sdsfree(tables);
    freeReplyObject(r);
    return;
}

// Helper functions
static void push_query_info(lua_State *L, const query_info_t *qi)
{
    lua_newtable(L);

    lua_pushinteger(L, qi->type);
    lua_setfield(L, -2, "type");

    lua_pushstring(L, qi->query);
    lua_setfield(L, -2, "query");

    lua_pushstring(L, qi->normalized);
    lua_setfield(L, -2, "normalized");

    lua_pushstring(L, qi->key);
    lua_setfield(L, -2, "key");

    lua_pushstring(L, qi->fingerprint);
    lua_setfield(L, -2, "fingerprint");

    lua_newtable(L);
    for (size_t i = 0; i < sds_array_len(qi->tables); ++i) {
        lua_pushstring(L, sds_array_get(qi->tables, i));
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "tables");
}

void cache_exec_lua_callback(cache_t *cache)
{
    const conf_callback_t *cb = cache->lua_cbs[cache->qi->type];
    debug("Calling lua for: %s - %s", cb->func_name, cache->qi->query);
    lua_State *L = cache->lua;
    lua_getglobal(L, cb->func_name);
    check(lua_isfunction(L, -1),
          "'%s' is not a valid lua function",
          cb->func_name);
    push_query_info(L, cache->qi);

    lua_pushlightuserdata(L, cache);

    int s = lua_pcall(L, 2, 0, 0);
    debug("Afet lua call....");
    check(s == LUA_OK,
          "Error calling Lua function %s: %s\n",
          cb->func_name,
          lua_tostring(L, -1));
    return;

error:
    lua_pop(L, 1);
    return;
}

// Stores data from redis hgetall, nsuring the order of the streams...
static void cache_fill_data_from_redis(cache_t *cache, const redisReply *r)
{
    size_t i = 0;

    cache->rd.n = 0;
    debug("\tfilling data - elements: %zu len: %zu", r->elements, r->len);
    if (r->len > 0) {
        debug("redisReply->str: %zu", r->len);
    }
    // Look for the number of streams stored in redis
    for (i = 0; i < r->elements; i += 2) {
        debug("\telement: %zu -> '%s' => '%s'",
              i,
              r->element[i]->str,
              r->element[i + 1]->str);
        if (r->element[i]->str && r->element[i + 1]->str) {
            if (strncmp("cache_data_n", r->element[i]->str, 12)) {
                debug("cache_data_n: %lld", r->element[i + 1]->integer);
                cache->rd.n = atoi(r->element[i + 1]->str);
                break;
            }
        }
    }
    debug("\telements in cache: %zu", cache->rd.n);

    /* if (cache->rd.n == 0) return; // There is no cache data */

    // realloc arrays if needed....
    if (cache->rd.n > cache->rd.m) {
        debug("\trealloc cache->rd from %zu to %zu", cache->rd.m, cache->rd.n);
        cache->rd.streams =
            realloc(cache->rd.streams, cache->rd.n * sizeof(char *));
        check_mem(cache->rd.streams);
        cache->rd.strlen =
            realloc(cache->rd.strlen, cache->rd.n * sizeof(size_t));
        check_mem(cache->rd.strlen);

        cache->rd.m = cache->rd.n;
    }

    // fill streams in order...
    int j = 0;
    for (i = 0; i < r->elements; i += 2) {
        debug("\tfill streams in order: %s -> %s",
              r->element[i]->str,
              r->element[i + 1]->str);
        if (r->element[i]->str && r->element[i + 1]->str) {
            if (sscanf(r->element[i]->str, "cache_data_%d", &j) == 1) {
                cache->rd.streams[j] = r->element[i + 1]->str;
                cache->rd.strlen[j]  = r->element[i + 1]->len;
            }
        }
    }

    return;

error:
    cache->rd.n = 0;
    return;
}

static redisContext *cache_new_redis_context(const conf_redis_t *r)
{
    redisReply   *reply = 0;
    redisContext *ctx   = 0;
    debug("New redis connection: %s:%d", r->host, r->port);
    ctx = redisConnect(r->host, r->port);
    check(ctx != NULL, "Cannot connect to redis");
    check(!ctx->err, "Error connecting to redis: %s", ctx->errstr);

    /* timeout comes in miliseconds */
    struct timeval timeout = {.tv_sec = 0, .tv_usec = r->timeout * 1000};
    if (r->timeout > 0) {
        int r = redisContextSetTimeout(ctx, timeout);
        if (r != REDIS_OK) {
            log_warn("could not set redis command timout: %s", ctx->errstr);
        }
    }
    redisEnableKeepAlive(ctx);

    if (r->password && sdslen(r->password) != 0) {
        if (r->username && sdslen(r->username) != 0) {
            reply = redisCommand(ctx, "auth %s %s", r->username, r->password);
        } else {
            reply = redisCommand(ctx, "auth %s", r->password);
        }
        check((reply == REDIS_OK) || (strncmp("OK", reply->str, 2) == 0),
              "User password invalid for %s:%d with %s/%s prefix %s: %s",
              r->host,
              r->port,
              r->username,
              r->password,
              r->key_prefix,
              ctx->errstr);

        freeReplyObject(reply);
    }
    debug("redis connection OK");

    return ctx;

error:
    return NULL;
}
