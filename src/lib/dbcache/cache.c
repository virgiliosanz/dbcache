#include <hiredis.h>
#include <string.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/redis.h>

#include <dbcache/redis_keys.h>

// -----------------------------------------------------------------
// Helper functions definition
static void cache_fill_data_from_redis(dynamic_string_array_s *sa,
                                       const redisReply *r);
static bool key_exists(cache_s *cache, const char *key);

// =================================================================
// exported functions in .h
//
cache_s *cache_new(const config_s *cfg, redisContext *redis) {
  cache_s *cache = 0;

  error_if(cfg == NULL, error, "Config is empty");
  error_if(redis == NULL, error, "redis instance is empty");

  cache =
      ALLOC_INIT(cache_s, {.prefix = cfg->redis.key_prefix, .redis = redis});
  error_if(cache == NULL, error, "no memory");

  return cache;

error:
  cache_free(cache);
  return NULL;
}

void cache_free(cache_s *cache) {
  if (!cache)
    return;

  ALLOC_FREE(cache);
}

bool cache_query_stored(cache_s *cache, const query_s *qi) {
  error_if(cache == NULL, error, "cache object is null");
  error_if(cache->redis == NULL, error, "redis instance is null");
  error_if(qi == NULL, error, "query info is null");

  KEY_QUERY(cache->key_query, cache->prefix, qi->key);
  return key_exists(cache, cache->key_query);

error:
  return false;
}

bool cache_fingerprint_stored(cache_s *cache, const query_s *qi) {
  error_if(cache == NULL, error, "cache object is null");
  error_if(cache->redis == NULL, error, "redis instance is null");
  error_if(qi == NULL, error, "query info is null");

  KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
  return key_exists(cache, cache->key_fingerprint);

error:
  return false;
}

bool cache_load(cache_s *cache, const query_s *qi, dynamic_string_array_s *sa) {
  redisReply *r = 0;

  error_if(cache == NULL, error, "cache object is empty");
  error_if(cache->redis == NULL, error, "redis instance is null");
  error_if(qi == NULL, error, "query info is empty");

  KEY_QUERY(cache->key_query, cache->prefix, qi->key);
  debug("Key: %s SQL: \n%s", cache->key_query, qi->query);

  REDIS_RUNCHECK(r, cache->redis, "HGETALL %s", cache->key_query);

  if (0 == r->elements) {
    trace("key %s empty -> no data", cache->key_query);
    goto notcached;
  }

  // The query is cached
  cache_fill_data_from_redis(sa, r);

  if (0 == dsa_len(sa)) {
    trace("query key '%s' 0 cached elements -> not cached", cache->key_query);
    goto notcached;
  }

  freeReplyObject(r);

  return true;

notcached:
  freeReplyObject(r);

error:
  return false;
}

void cache_store_query(cache_s *cache, const query_s *qi,
                       const dynamic_string_array_s *streams,
                       const double duration_millis, const size_t ttl) {
  redisReply *r = 0;

  error_if(cache == NULL, error, "cache object is empty");
  error_if(cache->redis == NULL, error, "redis instance is null");
  error_if(qi == NULL, error, "query info is empty");
  error_if(streams == NULL, error, "data streams are empty");

  int i = 0;
  const char *s = 0;

  KEY_QUERY(cache->key_query, cache->prefix, qi->key);
  KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);

  //  Add query to cache
  REDIS_RUNCHECK(r, cache->redis, "HSET %s fingerprint %s duration %f sql %s",
                 cache->key_query, cache->key_fingerprint, duration_millis,
                 qi->query);
  freeReplyObject(r);

  // Add cache data to key, only save data from server
  for (i = 0; i < (int)dsa_len(streams); i++) {
    s = dsa_string_get(streams, i);
    trace("[REDIS] HSET %s cache_data_%d (binary)", cache->key_query, i);
    r = redisCommand(cache->redis, "HSET %s cache_data_%d %b", cache->key_query,
                     i, s, dsa_string_len(streams, i));
    warn_if(r == NULL || r->type == REDIS_REPLY_ERROR,
            "hset '%s' cache_data: %s", cache->key_query, cache->redis->errstr);
    freeReplyObject(r);
  }

  if (ttl > 0) {
    REDIS_RUNCHECK(r, cache->redis, "EXPIRE %s %ld", cache->key_query, ttl);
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

void cache_store_fingerprint(cache_s *cache, const query_s *qi) {
  redisReply *r = 0;

  error_if(cache == NULL, error, "cache object is empty");
  error_if(cache->redis == NULL, error, "redis instance is null");
  error_if(qi == NULL, error, "query info is empty");

  size_t i = 0;
  const char *s = 0;

  //  ------ Transaction for fingerprint key hash tag
  //  Adding fingerprint hash (it may already exist)
  KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
  REDIS_RUNCHECK(r, cache->redis, "HSET %s type %s sql %s",
                 cache->key_fingerprint, QUERY_TYPE_TO_STRING[qi->type],
                 qi->normalized);
  freeReplyObject(r);

  KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type, cache->prefix,
                           QUERY_TYPE_TO_STRING[qi->type]);
  REDIS_RUNCHECK(r, cache->redis, "SADD %s %s", cache->key_fingerprints_in_type,
                 cache->key_fingerprint);
  freeReplyObject(r);

  // if there is no table in the query we don't save anything
  if (dsa_len(qi->tables) > 0) {
    // adding query_type and query to tables lists
    KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);
    for (i = 0; i < dsa_len(qi->tables); i++) {
      s = dsa_string_get(qi->tables, i);
      KEY_FINGERPRINTS_IN_TABLE(cache->key_fingerprints_in_table, cache->prefix,
                                s);
      REDIS_RUNCHECK(r, cache->redis, "SADD %s %s",
                     cache->key_fingerprints_in_table, cache->key_fingerprint);
      freeReplyObject(r);

      KEY_TABLES_LIST(cache->key_tables_list, cache->prefix);
      REDIS_RUNCHECK(r, cache->redis, "SADD %s %s", cache->key_tables_list, s);
      freeReplyObject(r);

      KEY_TABLES_IN_FINGERPRINT(cache->key_tables_in_fingerprint,
                                cache->key_fingerprint);
      REDIS_RUNCHECK(r, cache->redis, "SADD %s %s",
                     cache->key_tables_in_fingerprint, s);
      freeReplyObject(r);
    }
  }

error:

  return;
}

void cache_clean_for_table(cache_s *cache, const char *table_name) {
  redisReply *r = 0;

  error_if(cache == NULL, error, "cache data is empty");
  error_if(cache->redis == NULL, error, "redis is empty");
  error_if(table_name == NULL, error, "table name is null");
  error_if(table_name[0] == '\0', error, "table name is empty");

  // Get fingerprints in table
  KEY_FINGERPRINTS_IN_TABLE(cache->key_fingerprints_in_table, cache->prefix,
                            table_name);

  /* Do not do it, otherewise only delete SELECT staments
  // Only delete (invalidate cache) of select staments....
  KEY_FINGERPRINTS_IN_TYPE(cache->key_fingerprints_in_type, cache->prefix,
                           QUERY_TYPE_TO_STRING[QT_SELECT]);
    REDIS_RUNCHECK(r, cache->redis, "SINTER %s %s",
                   cache->key_fingerprints_in_type,
                   cache->key_fingerprints_in_table);
  */
  // Delete all the queries of the fingerprint
  REDIS_RUNCHECK(r, cache->redis, "SMEMBERS %s",
                 cache->key_fingerprints_in_table);
  if (r->elements == 0) {
    trace("No fingerprint for table %s", cache->key_fingerprints_in_table);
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

// TODO: Los fingerprints y su "info" no la borro, así que habrá que pasar un
// limpiador cada X tiempo
void cache_clean_for_fingerprint(cache_s *cache, const char *key_fingerprint) {
  redisReply *r01 = 0;
  redisReply *r02 = 0;
  size_t i = 0;

  error_if(cache == NULL, error, "cache data is empty");
  error_if(cache->redis == NULL, error, "resdis is empty");
  error_if(key_fingerprint == NULL, error, "fingerprint is null");
  error_if(key_fingerprint[0] == '\0', error, "fingerprint is empty");

  debug("\tFingerprint to delete: %s", key_fingerprint);

  // get fingerprint
  /* KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, key_fingerprint); */
  // get queries en fingerprint
  KEY_QUERIES_IN_FINGERPRINT(cache->key_queries_in_fingerprint,
                             cache->key_fingerprint);
  REDIS_RUNCHECK(r01, cache->redis, "SMEMBERS %s",
                 cache->key_queries_in_fingerprint);
  if (r01->type != REDIS_REPLY_ARRAY && r01->elements == 0) {
    warn("no queries saved for fingerprint %s (%s)", key_fingerprint,
         cache->key_queries_in_fingerprint);
    freeReplyObject(r01);
    goto out;
  }

  // delete queries
  debug("going to delete %zu queries", r01->elements);
  for (i = 0; i < r01->elements; i++) {
    REDIS_RUNCHECK(r02, cache->redis, "DEL %s", r01->element[i]->str);
    freeReplyObject(r02);
  }
  freeReplyObject(r01);

  // delete fingerprint queries list
  REDIS_RUNCHECK(r01, cache->redis, "DEL %s",
                 cache->key_queries_in_fingerprint);
  freeReplyObject(r01);

  /*  *** Do not delete the fingerprint information ***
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

  // delete fingerprint
  REDIS_RUNCHECK(r01, sock, cache->inst, "DEL %s", key_fingerprint);
  freeReplyObject(r01);

  // Aquí falta por borrar las keys de los timestamps...
*/
out:
error:
  return;
}

void cache_clean_query(cache_s *cache, const query_s *qi) {
  redisReply *r = 0;

  error_if(cache == NULL, error, "cache data is empty");
  error_if(cache->redis == NULL, error, "resdis pool is empty");
  error_if(qi == NULL, error, "query info is empty");

  // ------ Transaction for normalized key hash tag
  KEY_QUERY(cache->key_query, cache->prefix, qi->key);
  KEY_FINGERPRINT(cache->key_fingerprint, cache->prefix, qi->fingerprint);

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

// ===========================================================================
// Helper functions
// ===========================================================================
// Stores data from redis hgetall, nsuring the order of the streams...
static void cache_fill_data_from_redis(dynamic_string_array_s *sa,
                                       const redisReply *r) {
  size_t ids[r->elements];
  size_t n = 0;
  int j = 0;

  debug("\tfilling data - elements: %zu len: %zu", r->elements, r->len);

  // fill streams in order...
  for (size_t i = 0; i < r->elements; i += 2) {
    if (r->element[i]->str && r->element[i + 1]->str) {
      if (sscanf(r->element[i]->str, "cache_data_%d", &j) == 1) {
        ids[j] = i + 1;
        n++;
      }
    }
  }

  dsa_reset(sa);
  for (size_t i = 0; i < n; i++) {
    dsa_push(sa, r->element[ids[i]]->str, r->element[ids[i]]->len);
  }
}

static bool key_exists(cache_s *cache, const char *key) {

  redisReply *r = 0;
  bool cached = false;

  error_if(!cache, error, "cache struct is empty");
  error_if(cache->redis == NULL, error, "resdis pool is empty");
  error_if(!key, error, "key to look for is empty");

  REDIS_RUNCHECK(r, cache->redis, "EXISTS %s", key);
  if (r->integer > 0) {
    cached = true;
  }

  freeReplyObject(r);

  return cached;

error:
  return false;
}
