#include "redis.h"
#include <string.h>

#include <hiredis.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/query.h>

#define INITIAL_STREAMS_N (10)
#define MAX_KEY (512)
#define REDIS_MAX_COMMANDS_IN_TRANSACTION (1000)

// --------------- KEYS MACROS ----------------------------------------
// HASH: Query Key
#define KEY_QUERY(buff, prefix, fingerprint, query)                            \
        snprintf(buff,                                                         \
                 MAX_KEY,                                                      \
                 "{%s:fingerprint:%s}:query:%s",                               \
                 prefix,                                                       \
                 fingerprint,                                                  \
                 query);

// HASH: finger print key, AKA query type list
#define KEY_FINGERPRINT(buff, prefix, fingerprint)                             \
        snprintf(buff, MAX_KEY, "{%s:fingerprint:%s}", prefix, fingerprint)

// SET: list of queries for a query type list (fingerprint)
#define KEY_QUERIES_IN_FINGERPRINT(buff, prefix, fingerprint)                  \
        snprintf(                                                              \
            buff, MAX_KEY, "{%s:fingerprint:%s}:queries", prefix, fingerprint)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TABLE(buff, prefix, table)                         \
        snprintf(                                                              \
            buff, MAX_KEY, "{%s:info}:table:%s:fingerprints", prefix, table)

// SET: List of tables
#define KEY_TABLES_LIST(buff, prefix)                                          \
        snprintf(buff, MAX_KEY, "{%s:info}:tables", prefix);

// ---------- HASH NAMES MACROS --------------------------------------------

// ---------- UTILITY MACROS --------------------------------------------
#define BEGIN_TRANSACTION(sock, inst, r)                                       \
        r = redis_command(sock, inst, "MULTI");                                \
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,                     \
                "starting transaction: %s",                                    \
                redis_errstr(sock));                                           \
        freeReplyObject(r);

#define EXEC_TRANSACTION(sock, inst, r)                                        \
        r = redis_command(sock, inst, "EXEC");                                 \
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,                     \
                "commiting transaction: %s",                                   \
                redis_errstr(sock));                                           \
        freeReplyObject(r);

#define CHECK_REDIS_APPEND_REPLY(sock, r)                                      \
        warn_if(r == REDIS_ERR, "append: %s", redis_errstr(sock));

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

        sdsfree(cache->internal_tables);

        ALLOC_FREE(cache);
}

void cache_add_internal_tables(cache_t *cache, const char *internal_tables)
{
        cache->internal_tables =
            sdscat(cache->internal_tables, internal_tables);
        sdstolower(cache->internal_tables);
}

bool cache_query_stored(const cache_t *cache, const query_info_t *qi)
{
        redisReply     *r      = 0;
        redis_socket_t *sock   = 0;
        bool            cached = false;

        error_if(cache == NULL, error, "cache object is null");
        error_if(qi == NULL, error, "query info is null");

        if (!cache_is_cacheable(cache, qi)) {
                debug("query not cacheable:\n%s", qi->query);
                return false;
        }

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cannot get redis connection");

        char key[MAX_KEY + 1];
        KEY_QUERY(key, cache->prefix, qi->fingerprint, qi->key);
        r = redis_command(sock, cache->inst, "EXISTS %s", key);
        warn_if(r == NULL, "exists for '%s': %s", key, redis_errstr(sock));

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

bool cache_has_internal_tables(const cache_t *cache, const query_info_t *qi)
{
        for (size_t i = 0; i < sds_array_len(qi->tables); i++) {
                if (strstr(cache->internal_tables,
                           sds_array_get(qi->tables, i)) != NULL) {
                        return true;
                }
        }
        return false;
}

bool cache_is_cacheable(const cache_t *cache, const query_info_t *qi)
{
        if (qi->type == QT_PROCEDURE) return true;

        if (qi->type == QT_SELECT && sds_array_len(qi->tables) != 0) {
                return !cache_has_internal_tables(cache, qi);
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

        char key[MAX_KEY + 1];

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, notcached, "cannot get redis connection");

        KEY_QUERY(key, cache->prefix, qi->fingerprint, qi->key);
        trace("Key: %s SQL: \n%s", key, qi->query);

        r = redis_command(sock, cache->inst, "HGETALL %s", key);
        error_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                 notcached,
                 "redis hgetall for '%s': %s",
                 key,
                 redis_errstr(sock));

        if (0 == r->elements) goto notcached;

        // The query is cached
        cache_data_t data;
        cache_fill_data_from_redis(&data, r);

        if (0 == data.n) {
                trace("query key '%s' 0 cached elements -> not cached", key);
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
                       const size_t        ttl)
{
        redisReply     *r      = 0;
        redis_socket_t *sock   = 0;
        sds             tables = 0;

        error_if(cache == NULL, error, "cache object is empty");
        error_if(qi == NULL, error, "query info is empty");

        if (!cache_is_cacheable(cache, qi)) {
                info("session is not cacheable: %s", qi->query);
                return;
        }

        error_if(cache->inst == NULL, error, "redis pool instance is null");
        error_if(streams == NULL, error, "data streams are empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "error getting socket");

        tables = sds_array_join(qi->tables, ", ", sds_array_len(qi->tables));
        error_if(tables == NULL, error, "Error joining the list of tables");

        size_t i = 0;
        sds    s = 0;

        char key_fingerprint[MAX_KEY + 1] = {0};
        char key_query[MAX_KEY + 1]       = {0};
        char key[MAX_KEY + 1]             = {0};

        KEY_FINGERPRINT(key_fingerprint, cache->prefix, qi->fingerprint);
        KEY_QUERY(key_query, cache->prefix, qi->fingerprint, qi->key);

        trace("KEYS: fingerprint: %s query: %s fingerprint_list: %s tables: %s",
              key_fingerprint,
              key_query,
              key,
              tables);

        // ------ Transaction for fingerprint key hash tag
        // Adding fingerprint hash (it may already exist)
        r = redis_command(sock,
                          cache->inst,
                          "HSET %s tables %s sql %s",
                          key_fingerprint,
                          tables,
                          qi->normalized);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "hset for '%s': %s",
                key_fingerprint,
                redis_errstr(sock));
        freeReplyObject(r);

        // Add query to list of query type
        KEY_QUERIES_IN_FINGERPRINT(key, cache->prefix, qi->fingerprint);
        r = redis_command(sock, cache->inst, "SADD %s %s", key, key_query);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "sadd '%s' '%s': %s",
                key,
                key_query,
                redis_errstr(sock));
        freeReplyObject(r);

        // Add query to cache
        r = redis_command(sock,
                          cache->inst,
                          "HSET %s fingerprint %s sql %s",
                          key_query,
                          qi->fingerprint,
                          qi->query);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "hset '%s' '%s': %s",
                key_query,
                qi->fingerprint,
                redis_errstr(sock));
        freeReplyObject(r);

        // Add cache data to key, only save data from server
        for (i = 0; i < sds_array_len(streams); i++) {
                s = sds_array_get(streams, i);
                r = redis_command(sock,
                                  cache->inst,
                                  "HSET %s cache_data_%d %b",
                                  key_query,
                                  i,
                                  s,
                                  sdslen(s));
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "hset '%s' cache_data: %s",
                        key_query,
                        redis_errstr(sock));
                freeReplyObject(r);
        }

        if (ttl > 0) {
                r = redis_command(
                    sock, cache->inst, "EXPIRE %s %d", key_query, ttl);
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "expire '%s' %zu: %s",
                        key_query,
                        ttl,
                        redis_errstr(sock));
                freeReplyObject(r);
        }

        // ------ Transaction for info key hash tag
        //
        // adding query_type and query to tables lists
        // have to be made in twho transactions to avoid cross slots error.
        for (i = 0; i < sds_array_len(qi->tables); i++) {
                s = sds_array_get(qi->tables, i);
                KEY_FINGERPRINTS_IN_TABLE(key, cache->prefix, s);
                r = redis_command(
                    sock, cache->inst, "SADD %s %s", key, qi->fingerprint);
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "sadd '%s' '%s': %s",
                        key,
                        qi->fingerprint,
                        redis_errstr(sock));
                freeReplyObject(r);

                KEY_TABLES_LIST(key, cache->prefix);
                r = redis_command(sock, cache->inst, "SADD %s %s", key, s);
                warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                        "sadd '%s' '%s': %s",
                        key,
                        s,
                        redis_errstr(sock));
                freeReplyObject(r);
        }

        trace("all keys are saved.... this is called from LUA");

        sdsfree(tables);
        redis_release_socket(cache->inst, sock);
        return;

error:
        sdsfree(tables);
        freeReplyObject(r);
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

        char key[MAX_KEY + 1] = {0};

        // Get fingerprints in table
        KEY_FINGERPRINTS_IN_TABLE(key, cache->prefix, table_name);

        trace("Table key to delete: %s - %s", table_name, key);

        r = redis_command(sock, cache->inst, "SMEMBERS %s", key);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "smembers %s: %s",
                key,
                redis_errstr(sock));
        if (r->elements == 0) {
                trace("No elements in %s", key);
                goto error;
        }

        trace("elements for %s:  %zu | type: %d reply_map: %d reply_set %d",
              key,
              r->elements,
              r->type,
              REDIS_REPLY_MAP,
              REDIS_REPLY_SET);

        for (size_t i = 0; i < r->elements; i++) {
                trace("\tFingerprint to delete: %s", r->element[i]->str);
                cache_clean_for_fingerprint(cache, r->element[i]->str);
        }
        freeReplyObject(r);

        // delete fingerprint in table
        KEY_FINGERPRINTS_IN_TABLE(key, cache->prefix, table_name);
        r = redis_command(sock, cache->inst, "DEL %s", key);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "del '%s': %s",
                key,
                redis_errstr(sock));
        freeReplyObject(r);

        trace("deleting table %s from list of tables %s", table_name, key);

        KEY_TABLES_LIST(key, cache->prefix);
        r = redis_command(sock, cache->inst, "SREM %s %s", key, table_name);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "srem '%s' '%s': %s",
                key,
                table_name,
                redis_errstr(sock));

        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);
        return;

error:
        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);
        return;
}

void cache_clean_for_fingerprint(cache_t *cache, const char *fingerprint)
{
        redis_socket_t *sock             = 0;
        redisReply     *r01              = 0;
        redisReply     *r02              = 0;
        size_t          i                = 0;
        char            key[MAX_KEY + 1] = {0};
        sds            *tables           = 0;
        int             n                = 0;

        error_if(cache == NULL, error, "cache data is empty");
        error_if(cache->inst == NULL, error, "resdis pool is empty");
        error_if(fingerprint == NULL, error, "table name is null");
        error_if(fingerprint[0] == '\0', error, "table name is empty");

        sock = redis_get_socket(cache->inst);
        error_if(sock == NULL, error, "cache data is empty");

        trace("\tFingerprint to delete: %s", fingerprint);

        // get queries en fingerprint
        KEY_QUERIES_IN_FINGERPRINT(key, cache->prefix, fingerprint);
        r01 = redis_command(sock, cache->inst, "SMEMBERS %s", key);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "getting queries in fingerprint '%s': %s",
                key,
                redis_errstr(sock));
        if (r01->type != REDIS_REPLY_ARRAY && r01->elements == 0) {
                warn("no queries saved for fingerprint %s (%s)",
                     fingerprint,
                     key);
                freeReplyObject(r01);
                return;
        }

        for (i = 0; i < r01->elements; i++) {
                trace("ELEMENTS!! %zu: %s", i, r01->element[i]->str);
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
        KEY_QUERIES_IN_FINGERPRINT(key, cache->prefix, fingerprint);
        r01 = redis_command(sock, cache->inst, "DEL %s", key);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "del '%s' : %s",
                key,
                redis_errstr(sock));
        freeReplyObject(r01);

        // delete fingerprints in table lists
        KEY_FINGERPRINT(key, cache->prefix, fingerprint);
        r01 = redis_command(sock, cache->inst, "HGET %s tables", key);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "hget '%s' tables: %s",
                key,
                redis_errstr(sock));
        freeReplyObject(r01);

        trace("deleting tables in: %s (%d == nil %d string %d) ",
              r01->str,
              r01->type,
              REDIS_REPLY_NIL,
              REDIS_REPLY_STRING);

        if (r01->type != REDIS_REPLY_NIL && r01->type == REDIS_REPLY_STRING &&
            r01->str != NULL && r01->len > 0) {
                tables = sdssplitlen(r01->str, r01->len, ", ", 2, &n);

                trace("going to delete %d fingerprints in tables list", n);
                for (i = 0; i < (size_t)n; i++) {
                        KEY_FINGERPRINTS_IN_TABLE(
                            key, cache->prefix, tables[i]);
                        trace("\tSREM %s %s", key, fingerprint);
                        r01 = redis_command(
                            sock, cache->inst, "SREM %s %s", key, fingerprint);
                        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                                "srem '%s' '%s': %s",
                                key,
                                fingerprint,
                                redis_errstr(sock));
                        freeReplyObject(r01);
                }
                sdsfreesplitres(tables, n);
        }

        // delete fingerprint
        KEY_FINGERPRINT(key, cache->prefix, fingerprint);
        r01 = redis_command(sock, cache->inst, "DEL %s", key);
        warn_if(r01 == NULL || r01->type == REDIS_REPLY_ERROR,
                "del '%s' : %s",
                key,
                redis_errstr(sock));
        freeReplyObject(r01);

        redis_release_socket(cache->inst, sock);
        return;

error:
        if (tables) sdsfreesplitres(tables, n);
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

        char key[MAX_KEY + 1]      = {0};
        char key_list[MAX_KEY + 1] = {0};

        KEY_QUERY(key, cache->prefix, qi->fingerprint, qi->key);
        r = redis_command(sock, cache->inst, "DEL %s", key);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "del '%s' : %s",
                key,
                redis_errstr(sock));
        freeReplyObject(r);

        // fingerprint list
        KEY_QUERIES_IN_FINGERPRINT(key_list, cache->prefix, qi->fingerprint);
        r = redis_command(sock, cache->inst, "SREM %s %s", key_list, key);
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "srem '%s' '%s': %s",
                key_list,
                key,
                redis_errstr(sock));
        freeReplyObject(r);
        redis_release_socket(cache->inst, sock);
        return;

error:
        redis_release_socket(cache->inst, sock);
        freeReplyObject(r);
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
