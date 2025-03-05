#include "redis.h"
#include <string.h>

#include <hiredis.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/query.h>

// TODO: Cuando tenga los tipos, cambiar los borrados para borrar únicamente los
// select al limpiar cache.

#define INITIAL_STREAMS_N (10)
#define REDIS_MAX_COMMANDS_IN_TRANSACTION (1000)

// --------------- KEYS MACROS ----------------------------------------
// HASH: Query Key
#define KEY_QUERY(buff, prefix, query)                                         \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:queries:%s", prefix, query);

// HASH: finger print key, AKA query type list
#define KEY_FINGERPRINT(buff, prefix, fingerprint)                             \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:fingerprint:%s", prefix, fingerprint)

// SET: list of queries for a query type list (fingerprint)
#define KEY_QUERIES_IN_FINGERPRINT(buff, key_fingerprint)                      \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:queries", key_fingerprint)

// SET: list of tables in fingerprint
#define KEY_TABLES_IN_FINGERPRINT(buff, key_fingerprint)                       \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:tables", key_fingerprint)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TABLE(buff, prefix, table)                         \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:info:table:%s", prefix, table)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TYPE(buff, prefix, qi_type)                        \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:info:type:%s", prefix, qi_type)

// SET: List of tables
#define KEY_TABLES_LIST(buff, prefix)                                          \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:info:tables", prefix);

// -----------------------------------------------------------------
// Helper functions definition
static void cache_fill_data_from_redis(cache_data_t *data, const redisReply *r);

// =================================================================
// exported functions in .h
//
cache_t *cache_new(const config_t *cfg, redis_instance_t *inst)
{
        cache_t *cache = 0;

        error_if(cfg == NULL, error, "Config is empty");
        error_if(inst == NULL, error, "redis instance is empty");

        cache = ALLOC_INIT(
            cache_t,
            {.prefix = cfg->redis.key_prefix, .lua = cfg->lua, .inst = inst});
        error_if(cache == NULL, error, "no memory");

        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                cache->lua_cbs[i] = &cfg->callbacks[i];
        }

        cache->key_query                  = sdsempty();
        cache->key_fingerprint            = sdsempty();
        cache->key_queries_in_fingerprint = sdsempty();
        cache->key_tables_in_fingerprint  = sdsempty();
        cache->key_fingerprints_in_table  = sdsempty();
        cache->key_fingerprints_in_type   = sdsempty();
        cache->key_tables_list            = sdsempty();

        return cache;

error:
        cache_free(cache);
        return NULL;
}

void cache_free(cache_t *cache)
{
        if (!cache) return;

        sdsfree(cache->key_query);
        sdsfree(cache->key_fingerprint);
        sdsfree(cache->key_queries_in_fingerprint);
        sdsfree(cache->key_tables_in_fingerprint);
        sdsfree(cache->key_fingerprints_in_table);
        sdsfree(cache->key_fingerprints_in_type);
        sdsfree(cache->key_tables_list);

        ALLOC_FREE(cache);
}

bool cache_query_stored(cache_t *cache, const query_info_t *qi)
{
        redisReply     *r      = 0;
        redis_socket_t *sock   = 0;
        bool            cached = false;

        error_if(cache == NULL, error, "cache object is null");
        error_if(qi == NULL, error, "query info is null");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cannot get redis connection");
        KEY_QUERY(cache->key_query, cache->prefix, qi->key);
        r = redis_command(sock, cache->inst, "EXISTS %s", cache->key_query);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "exists for '%s': %s",
                cache->key_query,
                redis_errstr(sock));

        if (r->integer > 0) {
                cached = true;
        }

        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);

        return cached;

error:
        if (r) freeReplyObject(r);
        if (sock) redis_release_socket(cache->inst, sock);
        return false;
}

bool cache_is_cacheable(cache_t *cache, const query_info_t *qi)
{
        UNUSED(cache);
        if (qi->type == QT_PROCEDURE || qi->type == QT_SELECT) {
                return true;
        }

        return false;
}

bool cache_aside(cache_t            *cache,
                 const query_info_t *qi,
                 struct bufferevent *client_bev)
{
        redisReply     *r    = 0;
        redis_socket_t *sock = 0;

        error_if(cache == NULL, notcached, "cache object is empty");
        error_if(qi == NULL, notcached, "query info is empty");

        if (!cache_is_cacheable(cache, qi)) {
                trace("session is not cacheable: %s", qi->query);
                return false;
        }

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, notcached, "cannot get redis connection");

        KEY_QUERY(cache->key_query, cache->prefix, qi->key);
        trace("Key: %s SQL: \n%s", cache->key_query, qi->query);

        r = redis_command(sock, cache->inst, "HGETALL %s", cache->key_query);
        error_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                 notcached,
                 "redis hgetall for '%s': %s",
                 cache->key_query,
                 redis_errstr(sock));

        if (0 == r->elements) {
                trace("key %s empty -> no data", cache->key_query);
                goto notcached;
        }

        // The query is cached
        cache_data_t data;
        cache_fill_data_from_redis(&data, r);

        if (0 == data.n) {
                trace("query key '%s' 0 cached elements -> not cached",
                      cache->key_query);
                goto notcached;
        }

        trace("HIT! sending cached data to client!");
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

void cache_store_query(cache_t            *cache,
                       const query_info_t *qi,
                       const sds_array_t  *streams,
                       const double        duration_millis,
                       const size_t        ttl)
{
        redisReply     *r      = 0;
        redis_socket_t *sock   = 0;
        sds             tables = 0;

        error_if(cache == NULL, error, "cache object is empty");
        error_if(cache->inst == NULL, error, "redis pool instance is null");
        error_if(qi == NULL, error, "query info is empty");
        error_if(streams == NULL, error, "data streams are empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "error getting socket");

        // If len == 0, it returs a valid empty sds string
        tables = sds_array_join(qi->tables, ", ", sds_array_len(qi->tables));

        size_t i = 0;
        sds    s = 0;

        KEY_QUERY(cache->key_query, cache->prefix, qi->key);
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);

        trace("KEYS: fingerprint: %s query: %s tables: %s",
              cache->key_fingerprint,
              cache->key_query,
              tables);

        //  Add query to cache
        r = redis_command(sock,
                          cache->inst,
                          "HSET %s fingerprint %s duration %f sql %s",
                          cache->key_query,
                          cache->key_fingerprint,
                          duration_millis,
                          qi->query);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "hset '%s' fingerprint '%s' duration '%f': %s",
                cache->key_query,
                cache->key_fingerprint,
                duration_millis,
                redis_errstr(sock));
        freeReplyObject(r);

        // Add cache data to key, only save data from server
        for (i = 0; i < sds_array_len(streams); i++) {
                s = sds_array_get(streams, i);
                r = redis_command(sock,
                                  cache->inst,
                                  "HSET %s cache_data_%d %b",
                                  cache->key_query,
                                  i,
                                  s,
                                  sdslen(s));
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "hset '%s' cache_data: %s",
                        cache->key_query,
                        redis_errstr(sock));
                freeReplyObject(r);
        }

        if (ttl > 0) {
                r = redis_command(
                    sock, cache->inst, "EXPIRE %s %d", cache->key_query, ttl);
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "expire '%s' %zu: %s",
                        cache->key_query,
                        ttl,
                        redis_errstr(sock));
                freeReplyObject(r);
        }

        // Add query to list of query type
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   cache->key_fingerprint);
        r = redis_command(sock,
                          cache->inst,
                          "SADD %s %s",
                          cache->key_queries_in_fingerprint,
                          cache->key_query);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "sadd '%s' '%s': %s",
                cache->key_queries_in_fingerprint,
                cache->key_query,
                redis_errstr(sock));

        trace("cache data saved....");

error:
        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);
        return;
}

void cache_store_fingerprint(cache_t *cache, const query_info_t *qi)
{
        redisReply     *r    = 0;
        redis_socket_t *sock = 0;

        error_if(cache == NULL, error, "cache object is empty");
        error_if(qi == NULL, error, "query info is empty");
        error_if(cache->inst == NULL, error, "redis pool instance is null");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "error getting socket");

        // Si no vienen tablas no guardes nada en cache... procedures?
        /*
        if (sds_array_len(qi->tables) == 0) {
          trace("Tables empty fingerprint: %s key: %s query: %s",
        qi->fingerprint, qi->query, qi->query); return;
        }
      */

        size_t i = 0;
        sds    s = 0;

        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);

        trace("fingerprint: %s type: %s query: %s",
              cache->key_fingerprint,
              QUERY_TYPE_TO_STRING[qi->type],
              qi->normalized);

        //  ------ Transaction for fingerprint key hash tag
        //  Adding fingerprint hash (it may already exist)
        r = redis_command(sock,
                          cache->inst,
                          "HSET %s type %s sql %s",
                          cache->key_fingerprint,
                          QUERY_TYPE_TO_STRING[qi->type],
                          qi->normalized);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "hset for '%s': %s",
                cache->key_fingerprint,
                redis_errstr(sock));
        freeReplyObject(r);

        KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type,
                                 cache->prefix,
                                 QUERY_TYPE_TO_STRING[qi->type]);
        r = redis_command(sock,
                          cache->inst,
                          "SADD %s %s",
                          cache->key_fingerprints_in_type,
                          cache->key_fingerprint);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "hset for '%s': %s",
                cache->key_fingerprints_in_type,
                redis_errstr(sock));
        freeReplyObject(r);

        // adding query_type and query to tables lists
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        for (i = 0; i < sds_array_len(qi->tables); i++) {
                s = sds_array_get(qi->tables, i);
                KEY_FINGERPRINTS_IN_TABLE(
                    cache->key_fingerprints_in_table, cache->prefix, s);
                r = redis_command(sock,
                                  cache->inst,
                                  "SADD %s %s",
                                  cache->key_fingerprints_in_table,
                                  cache->key_fingerprint);
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "sadd '%s' '%s': %s",
                        cache->key_fingerprints_in_table,
                        cache->key_fingerprint,
                        redis_errstr(sock));
                freeReplyObject(r);

                KEY_TABLES_LIST(cache->key_tables_list, cache->prefix);
                r = redis_command(
                    sock, cache->inst, "SADD %s %s", cache->key_tables_list, s);
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "sadd '%s' '%s': %s",
                        cache->key_tables_list,
                        s,
                        redis_errstr(sock));
                freeReplyObject(r);

                KEY_TABLES_IN_FINGERPRINT(cache->key_tables_in_fingerprint,
                                          cache->key_fingerprint);
                r = redis_command(sock,
                                  cache->inst,
                                  "SADD %s %s",
                                  cache->key_tables_in_fingerprint,
                                  s);
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "sadd '%s' '%s': %s",
                        cache->key_tables_in_fingerprint,
                        s,
                        redis_errstr(sock));
                freeReplyObject(r);
        }

error:
        /* freeReplyObject(r); */
        redis_release_socket(cache->inst, sock);

        return;
}

void cache_clean_for_table(cache_t *cache, const char *table_name)
{
        redis_socket_t *sock = 0;
        redisReply     *r    = 0;

        error_if(cache == NULL, error, "cache data is empty");
        error_if(cache->inst == NULL, error, "resdis pool is empty");
        error_if(table_name == NULL, error, "table name is null");
        error_if(table_name[0] == '\0', error, "table name is empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "getting redis socket from pool");

        // Get fingerprints in table
        KEY_FINGERPRINTS_IN_TABLE(
            cache->key_fingerprints_in_table, cache->prefix, table_name);
        // Only delete (invalidate cache) of select staments....
        KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type,
                                 cache->prefix,
                                 QUERY_TYPE_TO_STRING[QT_SELECT]);
        trace("Table key to delete: inter of %s %s - %s",
              table_name,
              cache->key_fingerprints_in_type,
              cache->key_fingerprints_in_table);

        r = redis_command(sock,
                          cache->inst,
                          "SINTER %s %s",
                          cache->key_fingerprints_in_type,
                          cache->key_fingerprints_in_table);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "sinter %s %s: %s",
                cache->key_fingerprints_in_type,
                cache->key_fingerprints_in_table,
                redis_errstr(sock));
        if (r->elements == 0) {
                trace("No elements in inter %s %s",
                      cache->key_fingerprints_in_type,
                      cache->key_fingerprints_in_table);
                goto error;
        }

        // Delete each fingerprint
        for (size_t i = 0; i < r->elements; i++) {
                trace("\tFingerprint to delete: %s", r->element[i]->str);
                cache_clean_for_fingerprint(cache, r->element[i]->str);
        }
        freeReplyObject(r);

error:
        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);
        return;
}

void cache_clean_for_fingerprint(cache_t *cache, const char *key_fingerprint)
{
        redis_socket_t *sock = 0;
        redisReply     *r01  = 0;
        redisReply     *r02  = 0;
        size_t          i    = 0;

        error_if(cache == NULL, error, "cache data is empty");
        error_if(cache->inst == NULL, error, "resdis pool is empty");
        error_if(key_fingerprint == NULL, error, "fingerprint is null");
        error_if(key_fingerprint[0] == '\0', error, "fingerprint is empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cache data is empty");

        trace("\tFingerprint to delete: %s", key_fingerprint);

        // get queries en fingerprint
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   key_fingerprint);
        r01 = redis_command(sock,
                            cache->inst,
                            "SMEMBERS %s",
                            cache->key_queries_in_fingerprint);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "getting queries in fingerprint '%s': %s",
                cache->key_queries_in_fingerprint,
                redis_errstr(sock));
        if (r01->type != REDIS_REPLY_ARRAY && r01->elements == 0) {
                warn("no queries saved for fingerprint %s (%s)",
                     key_fingerprint,
                     cache->key_queries_in_fingerprint);
                freeReplyObject(r01);
                return;
        }

        // delete queries
        for (i = 0; i < r01->elements; i++) {
                trace("\t\tQuery to delete: %s", r01->element[i]->str);
                r02 = redis_command(
                    sock, cache->inst, "DEL %s", r01->element[i]->str);
                warn_if(r02 == NULL || r02->type == REDIS_REPLY_ERROR,
                        "del '%s': %s",
                        r01->element[i]->str,
                        redis_errstr(sock));
                freeReplyObject(r02);
        }
        freeReplyObject(r01);

        // delete fingerprint queries list
        r01 = redis_command(
            sock, cache->inst, "DEL %s", cache->key_queries_in_fingerprint);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "del '%s' : %s",
                cache->key_queries_in_fingerprint,
                redis_errstr(sock));
        freeReplyObject(r01);

        // ---------
        // delete fingerprints in table lists
        KEY_TABLES_IN_FINGERPRINT(cache->key_tables_in_fingerprint,
                                  key_fingerprint);
        r01 = redis_command(
            sock, cache->inst, "SMEMBERS %s", cache->key_tables_in_fingerprint);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "smembers '%s': %s",
                cache->key_tables_in_fingerprint,
                redis_errstr(sock));

        for (i = 0; i < r01->elements; i++) {
                KEY_FINGERPRINTS_IN_TABLE(cache->key_fingerprints_in_table,
                                          cache->prefix,
                                          r01->element[i]->str);
                r02 = redis_command(sock,
                                    cache->inst,
                                    "SREM %s %s",
                                    cache->key_fingerprints_in_table,
                                    key_fingerprint);
                warn_if(r02 == NULL || r02->type == REDIS_REPLY_ERROR,
                        "SREM '%s' '%s': %s",
                        cache->key_tables_in_fingerprint,
                        key_fingerprint,
                        redis_errstr(sock));
                freeReplyObject(r02);
        }
        freeReplyObject(r01);

        // delete fingerprint in table
        r01 = redis_command(
            sock, cache->inst, "DEL %s", cache->key_tables_in_fingerprint);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "del '%s': %s",
                cache->key_tables_in_fingerprint,
                redis_errstr(sock));
        freeReplyObject(r01);

        // Only SELECTs are deleted
        KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type,
                                 cache->prefix,
                                 QUERY_TYPE_TO_STRING[QT_SELECT]);
        r01 = redis_command(sock,
                            cache->inst,
                            "SREM %s %s",
                            cache->key_fingerprints_in_type,
                            key_fingerprint);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "SREM'%s' '%s': %s",
                cache->key_fingerprints_in_type,
                key_fingerprint,
                redis_errstr(sock));
        freeReplyObject(r01);

        // delete fingerprint
        r01 = redis_command(sock, cache->inst, "DEL %s", key_fingerprint);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "del '%s' : %s",
                key_fingerprint,
                redis_errstr(sock));
        freeReplyObject(r01);

error:
        if (sock) redis_release_socket(cache->inst, sock);
        return;
}

void cache_clean_query(cache_t *cache, const query_info_t *qi)
{
        redis_socket_t *sock = 0;
        redisReply     *r    = 0;

        error_if(cache == NULL, error, "cache data is empty");
        error_if(cache->inst == NULL, error, "resdis pool is empty");
        error_if(qi == NULL, error, "query info is empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cache data is empty");

        // ------ Transaction for normalized key hash tag

        KEY_QUERY(cache->key_query, cache->prefix, qi->key);
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);

        r = redis_command(sock, cache->inst, "DEL %s", cache->key_query);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "del '%s' : %s",
                cache->key_query,
                redis_errstr(sock));
        freeReplyObject(r);

        // fingerprint list
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   cache->key_fingerprint);
        r = redis_command(sock,
                          cache->inst,
                          "SREM %s %s",
                          cache->key_queries_in_fingerprint,
                          cache->key_query);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "srem '%s' '%s': %s",
                cache->key_queries_in_fingerprint,
                cache->key_query,
                redis_errstr(sock));
        freeReplyObject(r);

error:
        redis_release_socket(cache->inst, sock);
        return;
}

// ===========================================================================
// Helper functions
// ===========================================================================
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
                        if (sscanf(r->element[i]->str, "cache_data_%d", &j) ==
                            1) {
                                data->ids[j] = i + 1;
                                data->n++;
                        }
                }
        }
}
