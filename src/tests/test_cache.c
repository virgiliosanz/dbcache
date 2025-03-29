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
redis_instance_s *inst = 0;

char *test_init(void) {
  cfg = conf_load(lua_file);
  mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

  inst = redis_pool_create(&cfg->redis);
  mu_assert(inst, "creating redis pool");

  cache = cache_new(cfg, inst);
  mu_assert(cache, "creating cache");

  redis_socket_s *sock = redis_get_socket(inst);
  mu_assert(sock, "getting socket");

  redisReply *r = redis_command(sock, inst, "flushdb");

  freeReplyObject(r);
  redis_release_socket(inst, sock);

  return 0;
}

char *test_cache(void) {
  query_s *qi = query_info_alloc();
  mu_assert(qi, "cannot initizale query_info");
  bool ret = false;
  size_t n = 5;
  size_t len = 1024;
  char s[len + 1];

  string_stack_s *streams = string_stack_alloc(4, 100);
  for (size_t i = 0; i < n; i++) {
    for (size_t j = 0; j < len; j++) {
      s[j] = (j % 2) ? 'a' + i : '.';
    }
    s[len] = 0;

    streams = string_stack_push(streams, s);
    mu_assert(streams, "error adding string to list");
  }

  string_stack_s *from_cache = string_stack_alloc(3, 100);
  for (size_t i = 0; test_queries[i].query != 0; i++) {
    debug("==================================== TEST %zu "
          "===============================",
          i);
    query_parse(qi, test_queries[i].query, NULL);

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

    for (size_t i = 0; i < string_stack_len(streams); i++) {
      mu_assert(strcmp(string_stack_get(streams, i),
                       string_stack_get(from_cache, i)) == 0,
                "strings differ");
    }
    cache_clean_query(cache, qi);

    ret = cache_query_stored(cache, qi);
    mu_assert(ret == false, "query should be cached");

    cache_store_query(cache, qi, streams, 0.5, 0);
  }

  string_stack_free(streams);
  string_stack_free(from_cache);
  query_info_free(qi);
  return 0;
}

char *test_end(void) {
  conf_free(cfg);
  cache_free(cache);
  redis_pool_destroy(inst);
  pg_query_exit();
  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_init);

  mu_run_test(test_cache);
  /* mu_run_test(test_clean_for_table); */
  /* mu_run_test(test_clean_for_fingerprint); */

  mu_run_test(test_end);

  return NULL;
}

RUN_TESTS(all_tests)
