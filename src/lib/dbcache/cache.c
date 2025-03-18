#include "redis.h"
#include <string.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>

// -----------------------------------------------------------------
// Helper functions definition
static void cache_fill_data_from_redis(cache_data_s *data, const redisReply *r);

// =================================================================
// exported functions in .h
//
cache_s *cache_new(const config_s *cfg, redis_instance_s *inst)
{
        cache_s *cache = 0;

        error_if(cfg == NULL, error, "Config is empty");
        error_if(inst == NULL, error, "redis instance is empty");

        cache = ALLOC_INIT(
            cache_s,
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

void cache_free(cache_s *cache)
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

#define REDIS_RUNCHECK(r, sock, inst, cmd, ...)                                \
        r = redis_command(sock, inst, cmd, __VA_ARGS__);                       \
        warn_if(NULL == r || REDIS_REPLY_ERROR == r->type,                     \
                "'" cmd "': %s",                                               \
                __VA_ARGS__,                                                   \
                redis_errstr(sock))

bool cache_query_stored(cache_s *cache, const query_info_s *qi)
{
        redisReply     *r      = 0;
        redis_socket_s *sock   = 0;
        bool            cached = false;

        error_if(cache == NULL, error, "cache object is null");
        error_if(qi == NULL, error, "query info is null");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cannot get redis connection");

        KEY_QUERY(cache->key_query, cache->prefix, qi->key);
        REDIS_RUNCHECK(r, sock, cache->inst, "EXISTS %s", cache->key_query);

        if (r->integer > 0) {
                cached = true;
        }

        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);

        return cached;

error:
        if (sock) redis_release_socket(cache->inst, sock);
        return false;
}

bool cache_fingerprint_stored(cache_s *cache, const query_info_s *qi)
{
        redisReply     *r      = 0;
        redis_socket_s *sock   = 0;
        bool            cached = false;

        error_if(cache == NULL, error, "cache object is null");
        error_if(qi == NULL, error, "query info is null");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cannot get redis connection");

        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        REDIS_RUNCHECK(
            r, sock, cache->inst, "EXISTS %s", cache->key_fingerprint);

        if (r->integer > 0) {
                cached = true;
        }

        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);

        return cached;

error:
        if (sock) redis_release_socket(cache->inst, sock);
        return false;
}

bool cache_is_cacheable(cache_s *cache, const query_info_s *qi)
{
        UNUSED(cache);
        if (qi->type == QT_PROCEDURE || qi->type == QT_SELECT) {
                return true;
        }

        return false;
}

bool cache_aside(cache_s            *cache,
                 const query_info_s *qi,
                 struct bufferevent *client_bev)
{
        redisReply     *r    = 0;
        redis_socket_s *sock = 0;

        error_if(cache == NULL, notcached, "cache object is empty");
        error_if(qi == NULL, notcached, "query info is empty");

        if (!cache_is_cacheable(cache, qi)) {
                debug("session is not cacheable: %s", qi->query);
                return false;
        }

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, notcached, "cannot get redis connection");

        KEY_QUERY(cache->key_query, cache->prefix, qi->key);
        debug("Key: %s SQL: \n%s", cache->key_query, qi->query);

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
        cache_data_s data;
        cache_fill_data_from_redis(&data, r);

        if (0 == data.n) {
                trace("query key '%s' 0 cached elements -> not cached",
                      cache->key_query);
                goto notcached;
        }

        debug("HIT! sending cached data to client!");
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

void cache_store_query(cache_s            *cache,
                       const query_info_s *qi,
                       const sds_array_s  *streams,
                       const double        duration_millis,
                       const size_t        ttl)
{
        redisReply     *r      = 0;
        redis_socket_s *sock   = 0;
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

        debug("KEYS: fingerprint: %s query: %s tables: %s",
              cache->key_fingerprint,
              cache->key_query,
              tables);

        //  Add query to cache
        REDIS_RUNCHECK(r,
                       sock,
                       cache->inst,
                       "HSET %s fingerprint %s duration %f sql %s",
                       cache->key_query,
                       cache->key_fingerprint,
                       duration_millis,
                       qi->query);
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
                REDIS_RUNCHECK(r,
                               sock,
                               cache->inst,
                               "EXPIRE %s %ld",
                               cache->key_query,
                               ttl);
                freeReplyObject(r);
        }

        // Add query to list of query type
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   cache->key_fingerprint);
        REDIS_RUNCHECK(r,
                       sock,
                       cache->inst,
                       "SADD %s %s",
                       cache->key_queries_in_fingerprint,
                       cache->key_query);

        debug("cache data saved....");

error:
        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);
        return;
}

void cache_store_fingerprint(cache_s *cache, const query_info_s *qi)
{
        redisReply     *r    = 0;
        redis_socket_s *sock = 0;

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
        REDIS_RUNCHECK(r,
                       sock,
                       cache->inst,
                       "HSET %s type %s sql %s",
                       cache->key_fingerprint,
                       QUERY_TYPE_TO_STRING[qi->type],
                       qi->normalized);
        freeReplyObject(r);

        KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type,
                                 cache->prefix,
                                 QUERY_TYPE_TO_STRING[qi->type]);
        REDIS_RUNCHECK(r,
                       sock,
                       cache->inst,
                       "SADD %s %s",
                       cache->key_fingerprints_in_type,
                       cache->key_fingerprint);
        freeReplyObject(r);

        // adding query_type and query to tables lists
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        for (i = 0; i < sds_array_len(qi->tables); i++) {
                s = sds_array_get(qi->tables, i);
                KEY_FINGERPRINTS_IN_TABLE(
                    cache->key_fingerprints_in_table, cache->prefix, s);
                REDIS_RUNCHECK(r,
                               sock,
                               cache->inst,
                               "SADD %s %s",
                               cache->key_fingerprints_in_table,
                               cache->key_fingerprint);
                freeReplyObject(r);

                KEY_TABLES_LIST(cache->key_tables_list, cache->prefix);
                REDIS_RUNCHECK(r,
                               sock,
                               cache->inst,
                               "SADD %s %s",
                               cache->key_tables_list,
                               s);
                freeReplyObject(r);

                KEY_TABLES_IN_FINGERPRINT(cache->key_tables_in_fingerprint,
                                          cache->key_fingerprint);
                REDIS_RUNCHECK(r,
                               sock,
                               cache->inst,
                               "SADD %s %s",
                               cache->key_tables_in_fingerprint,
                               s);
                freeReplyObject(r);
        }

error:
        /* freeReplyObject(r); */
        redis_release_socket(cache->inst, sock);

        return;
}

void cache_clean_for_table(cache_s *cache, const char *table_name)
{
        redis_socket_s *sock = 0;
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

        REDIS_RUNCHECK(r,
                       sock,
                       cache->inst,
                       "SINTER %s %s",
                       cache->key_fingerprints_in_type,
                       cache->key_fingerprints_in_table);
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
        redis_release_socket(cache->inst, sock);
        return;
}

// TODO: pensar si el borrado de caché debería ser solo para las queries
// de forma que los fingerprints,tables y tipos queden con suciedad a limpiar
// desde la interfaz y/o desde un script de limpieza que se ejecute cada X
// tiempo...
void cache_clean_for_fingerprint(cache_s *cache, const char *key_fingerprint)
{
        redis_socket_s *sock = 0;
        redisReply     *r01  = 0;
        redisReply     *r02  = 0;
        size_t          i    = 0;

        error_if(cache == NULL, error, "cache data is empty");
        error_if(cache->inst == NULL, error, "resdis pool is empty");
        error_if(key_fingerprint == NULL, error, "fingerprint is null");
        error_if(key_fingerprint[0] == '\0', error, "fingerprint is empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cache data is empty");

        debug("\tFingerprint to delete: %s", key_fingerprint);

        // get queries en fingerprint
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   key_fingerprint);
        REDIS_RUNCHECK(r01,
                       sock,
                       cache->inst,
                       "SMEMBERS %s",
                       cache->key_queries_in_fingerprint);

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
                REDIS_RUNCHECK(
                    r02, sock, cache->inst, "DEL %s", r01->element[i]->str);
                freeReplyObject(r02);
        }
        freeReplyObject(r01);

        // delete fingerprint queries list
        REDIS_RUNCHECK(r01,
                       sock,
                       cache->inst,
                       "DEL %s",
                       cache->key_queries_in_fingerprint);
        freeReplyObject(r01);

        // ---------
        // delete fingerprints in table lists
        KEY_TABLES_IN_FINGERPRINT(cache->key_tables_in_fingerprint,
                                  key_fingerprint);
        REDIS_RUNCHECK(r01,
                       sock,
                       cache->inst,
                       "SMEMBERS %s",
                       cache->key_tables_in_fingerprint);

        for (i = 0; i < r01->elements; i++) {
                KEY_FINGERPRINTS_IN_TABLE(cache->key_fingerprints_in_table,
                                          cache->prefix,
                                          r01->element[i]->str);
                REDIS_RUNCHECK(r02,
                               sock,
                               cache->inst,
                               "SREM %s %s",
                               cache->key_fingerprints_in_table,
                               key_fingerprint);
                freeReplyObject(r02);
        }
        freeReplyObject(r01);

        // delete fingerprint in table
        REDIS_RUNCHECK(
            r01, sock, cache->inst, "DEL %s", cache->key_tables_in_fingerprint);
        freeReplyObject(r01);

        // Only SELECTs are deleted
        KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type,
                                 cache->prefix,
                                 QUERY_TYPE_TO_STRING[QT_SELECT]);
        REDIS_RUNCHECK(r01,
                       sock,
                       cache->inst,
                       "SREM %s %s",
                       cache->key_fingerprints_in_type,
                       key_fingerprint);
        freeReplyObject(r01);

        // delete fingerprint
        REDIS_RUNCHECK(r01, sock, cache->inst, "DEL %s", key_fingerprint);
        freeReplyObject(r01);

error:
        if (sock) redis_release_socket(cache->inst, sock);
        return;
}

void cache_clean_query(cache_s *cache, const query_info_s *qi)
{
        redis_socket_s *sock = 0;
        redisReply     *r    = 0;

        error_if(cache == NULL, error, "cache data is empty");
        error_if(cache->inst == NULL, error, "resdis pool is empty");
        error_if(qi == NULL, error, "query info is empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cache data is empty");

        // ------ Transaction for normalized key hash tag
        KEY_QUERY(cache->key_query, cache->prefix, qi->key);
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);

        REDIS_RUNCHECK(r, sock, cache->inst, "DEL %s", cache->key_query);
        freeReplyObject(r);

        // fingerprint list
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   cache->key_fingerprint);
        REDIS_RUNCHECK(r,
                       sock,
                       cache->inst,
                       "SREM %s %s",
                       cache->key_queries_in_fingerprint,
                       cache->key_query);
        freeReplyObject(r);

error:
        redis_release_socket(cache->inst, sock);
        return;
}

// ===========================================================================
// Helper functions
// ===========================================================================
// Stores data from redis hgetall, nsuring the order of the streams...
static void cache_fill_data_from_redis(cache_data_s *data, const redisReply *r)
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
