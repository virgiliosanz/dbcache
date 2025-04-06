#undef NDEBUG

#include <hiredis.h>
#include <pg_query.h>
#include <string.h>

#include <core/minunit.h>
#include <core/string.h>

#include <dbcache/cache.h>
#include <dbcache/redis.h>

#include "config_tests.h"

char *lua_file = "etc/test/test_db.lua";

cache_s *cache = 0;
config_s *cfg = 0;
redisContext *redis = 0;

char *test_init(void) {
  cfg = conf_load(lua_file);
  mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

  redis = redis_new(&cfg->redis);
  mu_assert(redis, "creating redis pool");

  cache = cache_new(cfg->redis.key_prefix, redis);
  mu_assert(cache, "creating cache");

  redisReply *r = redisCommand(redis, "flushdb");

  freeReplyObject(r);

  return 0;
}

char *test_cache(void) {
  query_s *qi = query_alloc();
  mu_assert(qi, "cannot initizale query_info");
  bool ret = false;
  size_t n = 5;
  size_t len = 1024;
  char s[len + 1];

  dynamic_string_array_s *streams = dsa_alloc(4, 100);
  for (size_t i = 0; i < n; i++) {
    for (size_t j = 0; j < len; j++) {
      s[j] = (j % 2) ? 'a' + i : '.';
    }
    s[len] = 0;

    dsa_push(streams, s, len);
    mu_assert(streams, "error adding string to list");
  }

  dynamic_string_array_s *from_cache = dsa_alloc(3, 100);
  for (size_t i = 0; test_queries[i].query != 0; i++) {
    debug("==================================== TEST %zu "
          "===============================",
          i);
    query_parse(qi, test_queries[i].query, NULL);
    if (dsa_len(qi->tables) < 1) {
      debug("Queries with no tables aren't cacheable") continue;
    }
    if (qi->fingerprint[0] == 0 || qi->key[0] == 0) {
      debug("Empty fingerprint or key queries can't be cached");
      continue;
    }

    ret = cache_query_stored(cache, qi);
    mu_assert(ret == false, "query should not be cached");

    ret = cache_fingerprint_stored(cache, qi);
    mu_assert(ret == false, "fingerprint should not be cached");

    cache_store_query(cache, qi, streams, 0.5, 0);
    ret = cache_query_stored(cache, qi);
    mu_assert(ret == true, "query should be cached");

    cache_store_fingerprint(cache, qi);
    ret = cache_fingerprint_stored(cache, qi);
    mu_assert(ret == true, "fingerprint should be in cache");

    ret = cache_fingerprint_stored(cache, qi);
    mu_assert(ret == true, "fingerprint should be in cache");

    ret = cache_load(cache, qi, from_cache);
    mu_assert(ret == true, "should cached");

    for (size_t i = 0; i < dsa_len(streams); i++) {
      mu_assert(strcmp(dsa_string_get(streams, i),
                       dsa_string_get(from_cache, i)) == 0,
                "strings differ");
    }
    cache_clean_query(cache, qi);

    ret = cache_query_stored(cache, qi);
    mu_assert(ret == false, "query should be cached");

    cache_store_query(cache, qi, streams, 0.5, 0);
    ret = cache_query_stored(cache, qi);
    mu_assert(ret == true, "query should be cached");

    cache_clean_for_fingerprint(cache, qi->fingerprint);
    ret = cache_query_stored(cache, qi);
    mu_assert(ret == false, "query should not be cached");
    cache_store_fingerprint(cache, qi);

    cache_store_query(cache, qi, streams, 0.5, 0);
    ret = cache_query_stored(cache, qi);
    mu_assert(ret == true, "query should be cached");

    if (dsa_len(qi->tables) > 0) {
      cache_clean_for_table(cache, dsa_string_get(qi->tables, 0));
      ret = cache_query_stored(cache, qi);
      mu_assert(ret == false, "query should not be cached");

      cache_store_query(cache, qi, streams, 0.5, 0);
      ret = cache_query_stored(cache, qi);
      mu_assert(ret == true, "query should be cached");
    }

    cache_store_query(cache, qi, streams, 0.5, 0);
  }

  dsa_free(streams);
  dsa_free(from_cache);
  query_free(qi);
  return 0;
}

char *test_end(void) {
  conf_free(cfg);
  cache_free(cache);
  pg_query_exit();
  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_init);
  mu_run_test(test_cache);
  mu_run_test(test_end);

  return NULL;
}

RUN_TESTS(all_tests)
