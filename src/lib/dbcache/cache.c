#include <hiredis.h>
#include <string.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/generics.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>
#include <dbcache/redis_keys.h>

// -----------------------------------------------------------------
// Helper functions definition
/*
static void cache_fill_data_from_redis(dynamic_string_array_s *sa,
                                       const redisReply *r);
*/
static bool key_exists(cache_s *cache, const char *key);

// =================================================================
// exported functions in .h
//
cache_s *cache_new(const char *prefix, redisContext *redis)
{
        cache_s *cache = 0;

        error_if(prefix == NULL, error, DBC_ERR_NULL_PTR);
        error_if(redis == NULL, error, DBC_ERR_NULL_PTR);

        cache = ALLOC_INIT(cache_s, {.prefix = prefix, .redis = redis});
        error_if(cache == NULL, error, DBC_ERR_NOMEM);

        return cache;

error:
        cache_free(cache);
        return NULL;
}

void cache_free(cache_s *cache)
{
        if (!cache)
                return;

        ALLOC_FREE(cache);
}

/**
 * Returns whether a query is in the cache
 */
bool cache_query_stored(cache_s *cache, const query_s *qi)
{
        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        KEY_QUERY(cache->key_query, cache->key_fingerprint, qi->key);
        return key_exists(cache, cache->key_query);

error:
        return false;
}

/**
 * Returns whether a fingerrint is in the cache. Even if there is no cached
 * queries stored...
 */
bool cache_fingerprint_stored(cache_s *cache, const query_s *qi)
{
        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        return key_exists(cache, cache->key_fingerprint);

error:
        return false;
}

/**
 * Load query cached data from redis. It returns only the "binary" data of the
 * query in a valid already created dynamic_string_array_s struct. It resets it
 * before...
 */
bool cache_load(cache_s *cache, const query_s *qi, dynamic_string_s *s)
{
        redisReply *r = 0;

        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);
        error_if(s == NULL, error, DBC_ERR_NULL_PTR);

        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        KEY_QUERY(cache->key_query, cache->key_fingerprint, qi->key);
        REDIS_RUNCHECK(r, cache->redis, "HGET %s cache_data", cache->key_query);

        if (0 == r->len) {
                goto notcached;
        }

        ds_strncpy(s, r->str, r->len);

        freeReplyObject(r);

        return true;

notcached:
        freeReplyObject(r);

error:
        return false;
}

void cache_store_query(cache_s *cache, const query_s *qi,
                       const dynamic_string_s *stream,
                       const double duration_millis, const size_t ttl)
{
        redisReply *r = 0;

        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);
        error_if(stream == NULL, error, DBC_ERR_NULL_PTR);

        error_if(ds_len(stream) <= 0, error, "cached data is empty");

        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        KEY_QUERY(cache->key_query, cache->key_fingerprint, qi->key);

        trace(
            "[REDIS] HSET %s fingerprint %s duration %f sql %20s... cache_data "
            "(binary data)",
            cache->key_query, cache->key_fingerprint, duration_millis,
            qi->query);

        r = redisCommand(
            cache->redis,
            "HSET %s fingerprint %s duration %f sql %s cache_data %b",
            cache->key_query, cache->key_fingerprint, duration_millis,
            qi->query, ds_str(stream), ds_len(stream));
        warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
                "hset '%s' cache_data: %s", cache->key_query,
                cache->redis->errstr);
        freeReplyObject(r);

        if (ttl > 0) {
                REDIS_RUNCHECK(r, cache->redis, "EXPIRE %s %ld",
                               cache->key_query, ttl);
                freeReplyObject(r);
        }

        // Add query to list of query type
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   cache->key_fingerprint);
        REDIS_RUNCHECK(r, cache->redis, "SADD %s %s",
                       cache->key_queries_in_fingerprint, cache->key_query);

        debug("cache data saved....");

error:
        freeReplyObject(r);
        return;
}

void cache_store_fingerprint(cache_s *cache, const query_s *qi)
{
        redisReply *r = 0;

        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        ssize_t i = 0;
        const char *s = 0;

        //  ------ Transaction for fingerprint key hash tag
        //  Adding fingerprint hash (it may already exist)
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        REDIS_RUNCHECK(r, cache->redis, "HSET %s type %s sql %s",
                       cache->key_fingerprint, query_type_str(qi->type),
                       qi->normalized);
        freeReplyObject(r);

        KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type, cache->prefix,
                                 query_type_str(qi->type));
        REDIS_RUNCHECK(r, cache->redis, "SADD %s %s",
                       cache->key_fingerprints_in_type, cache->key_fingerprint);
        freeReplyObject(r);

        // if there is no table in the query we don't save anything
        if (dsa_len(qi->tables) > 0) {
                // adding query_type and query to tables lists
                for (i = 0; i < dsa_len(qi->tables); i++) {
                        s = dsa_string_get(qi->tables, i);
                        KEY_FINGERPRINTS_IN_TABLE(
                            cache->key_fingerprints_in_table, cache->prefix, s);
                        REDIS_RUNCHECK(r, cache->redis, "SADD %s %s",
                                       cache->key_fingerprints_in_table,
                                       cache->key_fingerprint);
                        freeReplyObject(r);

                        KEY_TABLES_LIST(cache->key_tables_list, cache->prefix);
                        REDIS_RUNCHECK(r, cache->redis, "SADD %s %s",
                                       cache->key_tables_list, s);
                        freeReplyObject(r);

                        KEY_TABLES_IN_FINGERPRINT(
                            cache->key_tables_in_fingerprint,
                            cache->key_fingerprint);
                        REDIS_RUNCHECK(r, cache->redis, "SADD %s %s",
                                       cache->key_tables_in_fingerprint, s);
                        freeReplyObject(r);
                }
        }

error:

        return;
}

// TODO: Añadir fingerprint "exception" list
void cache_clean_for_table(cache_s *cache, const char *table_name)
{
        redisReply *r = 0;

        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(table_name == NULL, error, DBC_ERR_NULL_PTR);
        error_if(table_name[0] == '\0', error, DBC_ERR_NULL_PTR);

        // Get fingerprints in table
        KEY_FINGERPRINTS_IN_TABLE(cache->key_fingerprints_in_table,
                                  cache->prefix, table_name);

        /* Do not do it, otherewise only delete SELECT staments
          // Only delete (invalidate cache) of select staments....
          KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type,
          cache->prefix, query_type_str(QT_SELECT); REDIS_RUNCHECK(r,
          cache->redis, "SINTER %s %s", cache->key_fingerprints_in_type,
          cache->key_fingerprints_in_table);
        */
        // Delete all the queries of the fingerprint
        REDIS_RUNCHECK(r, cache->redis, "SMEMBERS %s",
                       cache->key_fingerprints_in_table);
        if (r->elements == 0) {
                trace("No fingerprint for table %s",
                      cache->key_fingerprints_in_table);
                freeReplyObject(r);
                goto error;
        }

        for (size_t i = 0; i < r->elements; i++) {
                cache_clean_for_fingerprint(cache, r->element[i]->str);
        }
        freeReplyObject(r);

error:
        return;
}

// NOTE: Los fingerprints y su "info" no la borro, así que habrá que pasar un
// limpiador cada X tiempo
void cache_clean_for_fingerprint(cache_s *cache, const char *key_fingerprint)
{
        redisReply *r01 = 0;
        redisReply *r02 = 0;
        size_t i = 0;

        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(key_fingerprint == NULL, error, DBC_ERR_NULL_PTR);
        error_if(key_fingerprint[0] == '\0', error, DBC_ERR_NULL_PTR);

        debug("\tFingerprint to delete: %s", key_fingerprint);

        // get fingerprint
        /* KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix,
         * key_fingerprint); */
        // get queries en fingerprint
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   cache->key_fingerprint);
        REDIS_RUNCHECK(r01, cache->redis, "SMEMBERS %s",
                       cache->key_queries_in_fingerprint);
        if (r01->type != REDIS_REPLY_ARRAY && r01->elements == 0) {
                warn("no queries saved for fingerprint %s (%s)",
                     key_fingerprint, cache->key_queries_in_fingerprint);
                freeReplyObject(r01);
                goto out;
        }

        // delete queries
        debug("going to delete %zu queries", r01->elements);
        for (i = 0; i < r01->elements; i++) {
                REDIS_RUNCHECK(r02, cache->redis, "DEL %s",
                               r01->element[i]->str);
                freeReplyObject(r02);
        }
        freeReplyObject(r01);

        // delete fingerprint queries list
        REDIS_RUNCHECK(r01, cache->redis, "DEL %s",
                       cache->key_queries_in_fingerprint);
        freeReplyObject(r01);

out:
error:
        return;
}

void cache_clean_query(cache_s *cache, const query_s *qi)
{
        redisReply *r = 0;

        error_if(cache == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

        // ------ Transaction for normalized key hash tag
        KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
        KEY_QUERY(cache->key_query, cache->key_fingerprint, qi->key);

        REDIS_RUNCHECK(r, cache->redis, "DEL %s", cache->key_query);
        freeReplyObject(r);

        // fingerprint list
        KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                                   cache->key_fingerprint);
        REDIS_RUNCHECK(r, cache->redis, "SREM %s %s",
                       cache->key_queries_in_fingerprint, cache->key_query);
        freeReplyObject(r);

error:
        return;
}

static bool key_exists(cache_s *cache, const char *key)
{
        redisReply *r = 0;
        bool cached = false;

        error_if(!cache, error, DBC_ERR_NULL_PTR);
        error_if(cache->redis == NULL, error, DBC_ERR_NULL_PTR);
        error_if(!key, error, DBC_ERR_NULL_PTR);

        REDIS_RUNCHECK(r, cache->redis, "EXISTS %s", key);
        if (r->integer > 0) {
                cached = true;
        }

        freeReplyObject(r);

        return cached;

error:
        return false;
}
