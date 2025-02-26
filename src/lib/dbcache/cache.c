#include <string.h>

#include <hiredis.h>

#include <core/dbg.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/query.h>

// Define the max number of streams that we can process
// Using this limit, means that the maximun server response can be
// about 4 Mb = 4096 * 1024
#define MAX_STREAMS (1024)

typedef struct cache_data {
    size_t n; // number of streams to be sent to the client from cache
    size_t ids[MAX_STREAMS]; // streams from server orderer
} cache_data_t;

typedef struct cache {
    redis_instance_t *inst;   // redis pool instance
    const sds         prefix; // redis prefix for this "proxy"

    // Internal database tables to be ignored
    sds internal_tables;

    // Request in current session
    sds_array_t        *streams; // requests from server
    const query_info_t *qi;      // query info data of current requests session

    // Lua Setup
    lua_State             *lua;
    const conf_callback_t *lua_cbs[QUERY_TYPES_N];
} cache_t;

// Helper functions
static void cache_fill_data_from_redis(cache_data_t *data, const redisReply *r);
static bool has_internal_tables(const cache_t *cache, const query_info_t *qi);
static void push_query_info(lua_State *L, const query_info_t *qi);

#define ERR_NO_MEMORY "not enough memory"
#define INITIAL_STREAMS_N (10)

cache_t *cache_new(const config_t *cfg, redis_instance_t *inst)
{
    cache_t *cache = 0;

    error_if(cfg == NULL, error, "Config is empty");
    error_if(inst == NULL, error, "redis instance is empty");

    cache = ALLOC_INIT(
        cache_t,
        {.prefix = cfg->redis.key_prefix, .lua = cfg->lua, .inst = inst});
    error_if(cache == NULL, error, ERR_NO_MEMORY);

    for (size_t i = 0; i < QUERY_TYPES_N; i++) {
        cache->lua_cbs[i] = &cfg->callbacks[i];
    }

    cache->qi = query_info_alloc();
    error_if(cache->qi == NULL, error, ERR_NO_MEMORY);

    cache->streams = sds_array_alloc(10);
    error_if(cache->streams == NULL, error, ERR_NO_MEMORY);

    // Convert the list of tables to a simple table and convert to lowercase
    cache->internal_tables = sdsempty();

    return cache;

error:
    cache_free(cache);
    return NULL;
}

void cache_free(cache_t *cache)
{
    if (!cache) return;

    sds_array_free(cache->streams);
    sdsfree(cache->internal_tables);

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

void cache_add_internal_tables(cache_t *cache, const char *internal_tables)
{
    cache->internal_tables = sdscat(cache->internal_tables, internal_tables);
    sdstolower(cache->internal_tables);
}

void cache_new_session(cache_t *cache, const query_info_t *qi)
{
    sds_array_reset(cache->streams);
    cache->qi = qi;
}

#define MAX_KEY (1024)
#define QUERY_KEY(buff, cache, qi)                                             \
    snprintf(buff,                                                             \
             MAX_KEY,                                                          \
             "{%s:normalized:%s}:query:%s",                                    \
             cache->prefix,                                                    \
             qi->fingerprint,                                                  \
             qi->key);

bool cache_query_stored(cache_t *cache, const query_info_t *qi)
{
    redisReply     *r      = 0;
    redis_socket_t *sock   = 0;
    bool            cached = false;

    error_if(cache == NULL, error, "cache object is null");

    if (!cache_is_cacheable(cache, qi)) {
        debug("query not cacheable:\n%s", qi->query);
        return false;
    }

    sock = redis_get_socket(cache->inst);
    error_if(sock == NULL, error, "cannot get redis connection");

    char key[MAX_KEY + 1];
    QUERY_KEY(key, cache, qi);
    r = redis_command(sock, cache->inst, "EXISTS %s", key);
    error_if(r == NULL,
             error,
             "redis hgetall for '%s': %s",
             key,
             redis_errstr(sock));

    trace("type: %d integer: %d value: %lld (%s)",
          r->type,
          REDIS_REPLY_INTEGER,
          r->integer,
          r->str);
    if (r->type == REDIS_REPLY_INTEGER) {
        if (r->integer > 0) {
            cached = true;
        }
    } else {
        warn("redis reply is not an integer.. :-?")
    }

    freeReplyObject(r);
    redis_release_socket(cache->inst, sock);
    return cached;

error:
    freeReplyObject(r);
    redis_release_socket(cache->inst, sock);
    return false;
}

bool cache_is_cacheable(cache_t *cache, const query_info_t *qi)
{
    if (cache->qi->type != QT_SELECT && cache->qi->type != QT_PROCEDURE) {
        return false;
    }

    return !has_internal_tables(cache, qi);
}

bool cache_aside(cache_t *cache, struct bufferevent *client_bev)
{
    redisReply     *r    = 0;
    redis_socket_t *sock = 0;

    if (!cache_is_cacheable(cache, cache->qi)) {
        trace("session is not cacheable: %s", cache->qi->query);
        return false;
    }

    char key[MAX_KEY + 1];

    sock = redis_get_socket(cache->inst);
    error_if(sock == NULL, notcached, "cannot get redis connection");

    QUERY_KEY(key, cache, cache->qi);
    trace("Key: %s SQL: \n%s", key, cache->qi->query);

    r = redis_command(sock, cache->inst, "HGETALL %s", key);
    error_if(r == NULL,
             notcached,
             "redis hgetall for '%s': %s",
             key,
             redis_errstr(sock));
    error_if(r->type == REDIS_REPLY_ERROR,
             notcached,
             "redis hgetall error for '%s': %s",
             key,
             redis_errstr(sock));
    /*
            if (r->type != REDIS_REPLY_ARRAY) {
                trace("query key '%s' not cached -> no data in redis", key);
                goto notcached;
            }
    */
    // The query is cached
    cache_data_t data;
    cache_fill_data_from_redis(&data, r);

    if (data.n == 0) {
        trace("query key '%s' 0 cached elements -> not cached", key);
        goto notcached;
    }

    trace("query cached!");
    for (size_t i = 0; i < data.n; i++) {
        bufferevent_write(client_bev,
                          r->element[data.ids[i]]->str,
                          r->element[data.ids[i]]->len);
    }
    freeReplyObject(r);
    redis_release_socket(cache->inst, sock);

    return true;

notcached:
    freeReplyObject(r);
    if (sock) redis_release_socket(cache->inst, sock);

    return false;
}

#define NORMALIZED_KEY(buff, cache, qi)                                        \
    snprintf(                                                                  \
        buff, MAX_KEY, "{%s:normalized:%s}", cache->prefix, qi->fingerprint)

#define NORMALIZED_LIST_KEY(buff, cache, qi)                                   \
    snprintf(buff,                                                             \
             MAX_KEY,                                                          \
             "{%s:normalized:%s}:queries",                                     \
             cache->prefix,                                                    \
             qi->fingerprint)

#define INFO_TABLE_NORMALIZED_KEY(buff, cache, table)                          \
    snprintf(                                                                  \
        buff, MAX_KEY, "{%s:info}:table:%s:normalized", cache->prefix, table)

#define INFO_TABLE_QUERY_KEY(buff, cache, table)                               \
    snprintf(buff, MAX_KEY, "{%s:info}:table:%s:query", cache->prefix, table);

#define INFO_QUERY_LIST_KEY(buff, cache)                                       \
    snprintf(buff, MAX_KEY, "{%s:info}:queries", cache->prefix)

#define INFO_TABLE_LIST_KEY(buff, cache)                                       \
    snprintf(buff, MAX_KEY, "{%s:info}:tables", cache->prefix);

#define BEGIN_TRANSACTION(inst, sock, r)                                       \
    r = redis_command(sock, inst, "MULTI");                                    \
    error_if(r == NULL || r->type == REDIS_REPLY_ERROR,                        \
             error,                                                            \
             "starting transaction: %s",                                       \
             redis_errstr(sock));                                              \
    freeReplyObject(r);

#define EXEC_TRANSACTION(inst, sock, r)                                        \
    r = redis_command(sock, inst, "EXEC");                                     \
    error_if(r == NULL || r->type == REDIS_REPLY_ERROR,                        \
             error,                                                            \
             "commiting transaction: %s",                                      \
             redis_errstr(sock));                                              \
    freeReplyObject(r);

void cache_store_query(cache_t *cache, const size_t ttl)
{
    redisReply       *r      = 0;
    redis_socket_t   *sock   = 0;
    redis_instance_t *inst   = 0;
    sds               tables = 0;

    error_if(cache == NULL, error, "cache objet is null");
    error_if(cache->inst == NULL, error, "redis pool instance is null");

    if (cache->qi->type != QT_SELECT && cache->qi->type != QT_PROCEDURE) {
        warn("only selects and certain prpcedures can be cached");
        return;
    }

    size_t i   = 0;
    sds    s   = 0;
    int    ret = 0;

    char normalized_key[MAX_KEY + 1]      = {0};
    char query_key[MAX_KEY + 1]           = {0};
    char normalized_list_key[MAX_KEY + 1] = {0};

    inst = cache->inst;
    sock = redis_get_socket(inst);
    error_if(sock == NULL, error, "error getting socket");

    const query_info_t *qi = cache->qi;
    tables = sds_array_join(qi->tables, ",", sds_array_len(qi->tables));
    error_if(tables == NULL, error, "Error joining the list of tables");

    NORMALIZED_KEY(normalized_key, cache, qi);
    QUERY_KEY(query_key, cache, qi);
    NORMALIZED_LIST_KEY(normalized_list_key, cache, qi);

    trace("KEYS: normalized: %s query: %s normalized_list: %si tables: %s",
          normalized_key,
          query_key,
          normalized_list_key,
          tables);

    // Start process
    BEGIN_TRANSACTION(inst, sock, r);

    // Adding normalized query (it may already exist)
    ret = redis_append_command(sock,
                               inst,
                               "HSET %s normalized %s tables %s statement %s",
                               normalized_key,
                               qi->fingerprint,
                               tables,
                               qi->normalized);
    error_if(
        ret == REDIS_ERR, error, "error in command: %s", redis_errstr(sock));

    // Add query to list of query type
    ret = redis_append_command(
        sock, inst, "SADD %s %s", normalized_list_key, query_key);
    error_if(
        ret == REDIS_ERR, error, "error in command: %s", redis_errstr(sock));
    // Add query to cache
    ret = redis_append_command(sock,
                               inst,
                               "HSET %s normalized %s statement %s",
                               query_key,
                               qi->fingerprint,
                               qi->query);
    error_if(
        ret == REDIS_ERR, error, "error in command: %s", redis_errstr(sock));

    // Add cache data to key, only save data from server
    for (i = 0; i < sds_array_len(cache->streams); i++) {
        s   = sds_array_get(cache->streams, i);
        ret = redis_append_command(
            sock, inst, "HSET %s cache_data_%d %b", query_key, i, s, sdslen(s));
        error_if(ret == REDIS_ERR,
                 error,
                 "error in command: %s",
                 redis_errstr(sock));
    }

    if (ttl > 0) {
        ret = redis_append_command(sock, inst, "EXPIRE %s %d", query_key, ttl);
        error_if(ret == REDIS_ERR,
                 error,
                 "error in command: %s",
                 redis_errstr(sock));
    }

    EXEC_TRANSACTION(inst, sock, r);

    // adding query_type and query to tables lists
    // have to be made in twho transactions to avoid cross slots error.
    BEGIN_TRANSACTION(inst, sock, r);
    for (i = 0; i < sds_array_len(qi->tables); i++) {
        s = sds_array_get(qi->tables, i);
        INFO_TABLE_NORMALIZED_KEY(normalized_list_key, cache, s);
        ret = redis_append_command(
            sock, inst, "SADD %s %s", normalized_list_key, normalized_key);
        error_if(ret == REDIS_ERR,
                 error,
                 "error in command: %s",
                 redis_errstr(sock));

        INFO_TABLE_QUERY_KEY(normalized_list_key, cache, s);
        ret = redis_append_command(
            sock, inst, "SADD %s %s", normalized_list_key, query_key);
        error_if(ret == REDIS_ERR,
                 error,
                 "error in command: %s",
                 redis_errstr(sock));

        INFO_TABLE_LIST_KEY(normalized_list_key, cache);
        ret = redis_append_command(
            sock, inst, "SADD %s %s", normalized_list_key, s);
        error_if(ret == REDIS_ERR,
                 error,
                 "error in command: %s",
                 redis_errstr(sock));
    }

    INFO_QUERY_LIST_KEY(normalized_list_key, cache);
    ret = redis_append_command(
        sock, inst, "SADD %s %s", normalized_list_key, normalized_key);
    error_if(
        ret == REDIS_ERR, error, "error in command: %s", redis_errstr(sock));

    EXEC_TRANSACTION(inst, sock, r);

    trace("all keys are saved.... this is called from LUA");

    sdsfree(tables);
    trace("releasing socket -> store ok");
    redis_release_socket(inst, sock);
    return;

error:
    sdsfree(tables);
    freeReplyObject(r);
    trace("releasing socket -> store error");
    redis_release_socket(inst, sock);

    return;
}

void cache_exec_lua_callback(cache_t *cache)
{
    const conf_callback_t *cb = cache->lua_cbs[cache->qi->type];
    trace("Calling lua for: %s - (%s - %s)",
          cb->func_name,
          cache->qi->fingerprint,
          cache->qi->key);

    if (has_internal_tables(cache, cache->qi)) {
        trace("do not run lua on internal database tables: %s",
              cache->qi->query);
        return;
    }

    trace("SQL from lua:\n%s", cache->qi->query);

    lua_State *L = cache->lua;
    lua_getglobal(L, cb->func_name);
    error_if(lua_isfunction(L, -1) == 0,
             error,
             "'%s' is not a valid lua function",
             cb->func_name);
    push_query_info(L, cache->qi);

    lua_pushlightuserdata(L, cache);

    int s = lua_pcall(L, 2, 0, 0);
    debug("After lua call....");
    error_if(s != LUA_OK,
             error,
             "Error calling Lua function %s: %s\n",
             cb->func_name,
             lua_tostring(L, -1));

    return;

error:
    lua_pop(L, 1);
    return;
}

// ===========================================================================
// Helper functions
// ===========================================================================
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

static bool has_internal_tables(const cache_t *cache, const query_info_t *qi)
{
    for (size_t i = 0; i < sds_array_len(qi->tables); i++) {
        if (strstr(cache->internal_tables, sds_array_get(qi->tables, i)) !=
            NULL) {
            return true;
        }
    }
    return false;
}

// Stores data from redis hgetall, nsuring the order of the streams...
static void cache_fill_data_from_redis(cache_data_t *data, const redisReply *r)
{
    size_t i = 0;

    debug("\tfilling data - elements: %zu len: %zu", r->elements, r->len);

    // fill streams in order...
    int j   = 0;
    data->n = 0;
    for (i = 0; i < r->elements; i += 2) {
        if (r->element[i]->str && r->element[i + 1]->str) {
            if (sscanf(r->element[i]->str, "cache_data_%d", &j) == 1) {
                data->ids[j] = i + 1;
                data->n++;
            }
        }
    }
}
