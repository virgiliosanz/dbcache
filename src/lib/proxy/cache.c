// #define DEBUG_HERE

#include <async.h>
#include <hiredis.h>
#include <string.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <common/generics.h>
#include <common/lua.h>
#include <common/redis.h>
#include <common/redis_keys.h>

#include <proxy/cache.h>
#include <proxy/query.h>
// -----------------------------------------------------------------
// Helper functions
// -----------------------------------------------------------------
static void clean_fingerprints_cb(redisAsyncContext *c, void *r, void *d);
static void clean_queries_cb(redisAsyncContext *c, void *r, void *d);
static void clean_session_cb(redisAsyncContext *c, void *reply, void *d);

#ifndef DEBUG_HERE
#define cache_redis_cb NULL
#else
#define cache_redis_cb debug_commands_cb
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

// -----------------------------------------------------------------
// Implementtion functions
// -----------------------------------------------------------------
cache_s *cache_alloc(const char *prefix, redisAsyncContext *redis)
{
        cache_s *cache = 0;

        error_if(prefix == NULL, error, DBC_ERR_NULL_PTR);
        error_if(redis == NULL, error, DBC_ERR_NULL_PTR);

        cache = ALLOC_INIT(cache_s, { .prefix = prefix, .redis = redis });
        error_if(cache == NULL, error, DBC_ERR_NOMEM);

        return cache;

error:
        cache_free(cache);
        return NULL;
}

void cache_free(cache_s *cache)
{
        if (!cache) return;

        ALLOC_FREE(cache);
}

void cache_store_query(cache_s *cache, const query_s *qi,
                       const dynamic_string_s *stream,
                       const double duration_millis, const size_t ttl,
                       lua_db_session_s *sess)
{
        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);
        error_if(stream == NULL, error, DBC_ERR_NULL_PTR);

        error_if(ds_len(stream) <= 0, error, "cached data is empty");

        char key_fingerprint[KEY_MAX_SIZE];
        char key_query[KEY_MAX_SIZE];

        KEY_FINGERPRINT(key_fingerprint, cache->prefix, qi->fingerprint);
        KEY_QUERY(key_query, key_fingerprint, qi->key);

        debug("[REDIS] HSET %s fingerprint %s duration %f sql %20s... cache_data "
              "(binary data)",
              key_query, key_fingerprint, duration_millis, qi->query);

        redisAsyncCommand(
                cache->redis, cache_redis_cb, NULL,
                "HSET %s fingerprint %s duration %f sql %s cache_data %b",
                key_query, key_fingerprint, duration_millis, qi->query,
                ds_str(stream), ds_len(stream));

        if (ttl > 0) {
                REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL,
                                     "EXPIRE %s %ld", key_query, ttl);
        }

        // Add query to list of query type
        char key_queries_in_fingerprint[KEY_MAX_SIZE];
        KEY_QUERIES_IN_FINGERPRINT(key_queries_in_fingerprint, key_fingerprint);
        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL, "SADD %s %s",
                             key_queries_in_fingerprint, key_query);

        REDIS_ASYNC_RUNCHECK(cache->redis, clean_session_cb, sess, "%s",
                             "PING");

error:
        return;
}

void cache_store_fingerprint(cache_s *cache, const query_s *qi)
{
        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        ssize_t     i = 0;
        const char *s = 0;

        //  ------ Transaction for fingerprint key hash tag
        //  Adding fingerprint hash (it may already exist)
        char key_fingerprint[KEY_MAX_SIZE];
        KEY_FINGERPRINT(key_fingerprint, cache->prefix, qi->fingerprint);
        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL,
                             "HSET %s type %s sql %s", key_fingerprint,
                             query_type_str(qi->type), qi->normalized);

        char key_fingerprints_in_type[KEY_MAX_SIZE];
        KEY_FINGERPRINTS_IN_TYPE(key_fingerprints_in_type, cache->prefix,
                                 query_type_str(qi->type));
        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL, "SADD %s %s",
                             key_fingerprints_in_type, key_fingerprint);

        // if there is no table in the query we don't save anything
        char key_fingerprints_in_table[KEY_MAX_SIZE];
        char key_tables_list[KEY_MAX_SIZE];
        char key_tables_in_fingerprint[KEY_MAX_SIZE];
        if (dsa_len(qi->tables) > 0) {
                // adding query_type and query to tables lists
                for (i = 0; i < dsa_len(qi->tables); i++) {
                        s = dsa_string_get(qi->tables, i);
                        KEY_FINGERPRINTS_IN_TABLE(key_fingerprints_in_table,
                                                  cache->prefix, s);
                        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL,
                                             "SADD %s %s",
                                             key_fingerprints_in_table,
                                             key_fingerprint);

                        KEY_TABLES_LIST(key_tables_list, cache->prefix);
                        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL,
                                             "SADD %s %s", key_tables_list, s);

                        KEY_TABLES_IN_FINGERPRINT(key_tables_in_fingerprint,
                                                  key_fingerprint);
                        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL,
                                             "SADD %s %s",
                                             key_tables_in_fingerprint, s);
                }
        }

error:
        return;
}

// TODO: Añadir fingerprint and query "exception" list...
void cache_clean_for_table(cache_s *cache, const char *table_name,
                           lua_db_session_s *sess)
{
        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(table_name == NULL, error, DBC_ERR_NULL_PTR);
        error_if(table_name[0] == '\0', error, DBC_ERR_NULL_PTR);

        // Get fingerprints in table
        char key_fingerprints_in_table[KEY_MAX_SIZE];
        KEY_FINGERPRINTS_IN_TABLE(key_fingerprints_in_table, cache->prefix,
                                  table_name);

        // TODO: Make a copy of the key and release it in clean_fingerprints_cb
        REDIS_ASYNC_RUNCHECK(cache->redis, clean_fingerprints_cb, cache,
                             "SMEMBERS %s", key_fingerprints_in_table);

        REDIS_ASYNC_RUNCHECK(cache->redis, clean_session_cb, sess, "%s",
                             "PING");

error:
        return;
}

// NOTE: Los fingerprints y su "info" no la borro, así que habrá que pasar un
// limpiador cada X tiempo
void cache_clean_for_fingerprint(cache_s *cache, const char *key_fingerprint,
                                 lua_db_session_s *sess)
{
        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(key_fingerprint == NULL, error, DBC_ERR_NULL_PTR);
        error_if(key_fingerprint[0] == '\0', error, DBC_ERR_NULL_PTR);

        debug("\tFingerprint to delete: %s", key_fingerprint);

        // get queries en fingerprint
        char key_queries_in_fingerprint[KEY_MAX_SIZE];
        KEY_QUERIES_IN_FINGERPRINT(key_queries_in_fingerprint, key_fingerprint);

        // TODO: Make a copy of the key and release it in clean_queries_cb
        REDIS_ASYNC_RUNCHECK(cache->redis, clean_queries_cb, cache,
                             "SMEMBERS %s", key_queries_in_fingerprint);

        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL, "DEL %s",
                             key_queries_in_fingerprint);

        REDIS_ASYNC_RUNCHECK(cache->redis, clean_session_cb, sess, "%s",
                             "PING");

error:
        return;
}

void cache_clean_query(cache_s *cache, const query_s *qi,
                       lua_db_session_s *sess)
{
        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        // ------ Transaction for normalized key hash tag
        char key_fingerprint[KEY_MAX_SIZE];
        KEY_FINGERPRINT(key_fingerprint, cache->prefix, qi->fingerprint);

        char key_query[KEY_MAX_SIZE];
        KEY_QUERY(key_query, key_fingerprint, qi->key);
        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL, "DEL %s",
                             key_query);

        // fingerprint list
        char key_queries_in_fingerprint[KEY_MAX_SIZE];
        KEY_QUERIES_IN_FINGERPRINT(key_queries_in_fingerprint, key_fingerprint);
        REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL, "SREM %s %s",
                             key_queries_in_fingerprint, key_query);

        REDIS_ASYNC_RUNCHECK(cache->redis, clean_session_cb, sess, "%s",
                             "PING");

error:
        return;
}

// -----------------------------------------------------------------
// Helper functions
// -----------------------------------------------------------------
static void clean_fingerprints_cb(redisAsyncContext *c, void *reply, void *d)
{
        cache_s    *cache = d;
        redisReply *r     = reply;
        if (r == NULL) {
                const char *msg = c->errstr ? c->errstr : "Unknown error";
                error("cleanning fingerprint: %s", msg);
                return;
        }

        if (r->elements == 0) {
                // debug("No fingerprints for table %s",
                //       cache->key_fingerprints_in_table);
                return;
        }

        for (size_t i = 0; i < r->elements; i++) {
                cache_clean_for_fingerprint(cache, r->element[i]->str, NULL);
        }
}

static void clean_queries_cb(redisAsyncContext *c, void *reply, void *d)
{
        cache_s    *cache = d;
        redisReply *r     = reply;
        if (r == NULL) {
                const char *msg = c->errstr ? c->errstr : "Unknown error";
                error("cleanning queries for fingerprint: %s", msg);
                return;
        }

        if (r->elements == 0) {
                // debug("No queries for fingerprint %s",
                //       cache->key_fingerprints_in_table);
                return;
        }

        // debug("fingerprint: %s will delete %zu queries", cache->key_fingerprint,
        //       r->elements);
        for (size_t i = 0; i < r->elements; i++) {
                REDIS_ASYNC_RUNCHECK(cache->redis, cache_redis_cb, NULL,
                                     "DEL %s", r->element[i]->str);
        }
}

static void clean_session_cb(redisAsyncContext *c, void *reply, void *d)
{
        UNUSED(c);
        UNUSED(reply);

        lua_db_session_s *sess = d;
        lua_db_session_free(sess);
}
