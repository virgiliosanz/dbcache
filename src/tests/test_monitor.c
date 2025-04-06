#undef NDEBUG
#include <hiredis.h>
#include <pg_query.h>

#include <stdlib.h>
#include <time.h>

#include <core/minunit.h>

#include <dbcache/monitor.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>

#include "config_tests.h"

char *lua_file = "etc/test/test_db.lua";
config_s *cfg = 0;
redisContext *redis = 0;

int rand_v(int min, int max) {
  return min + (int)(rand() / (double)(RAND_MAX + 1.0) * (max - min + 1));
}

char *test_start(void) {
  cfg = conf_load(lua_file);
  mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

  redis = redis_new(&cfg->redis);
  mu_assert(redis, "Unable to get redis socket");

  redisReply *r = redisCommand(redis, "flushall");
  mu_assert(r, "redis error: %s", redis->errstr);

  freeReplyObject(r);
  return 0;
}

char *test_add_events(void) {
  query_s *qi;
  monitor_s *mon = monitor_new(cfg->redis.key_prefix, redis);
  test_queries_s *test_query = test_queries;

  qi = query_alloc();
  mu_assert(qi, "no memory");

  srand(time(NULL));
  while (test_query->query != 0) {
    query_parse(qi, test_query->query, NULL);
    monitor_trace(mon, qi, rand() % 2, rand_v(50, 300));

    monitor_cached(mon, qi);
    test_query++;
  }

  monitor_cleaned_by(mon, "table", "users");
  monitor_cleaned_by(mon, "fingerprint", qi->fingerprint);

  monitor_free(mon);
  query_free(qi);

  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_start);
  mu_run_test(test_add_events);
  pg_query_exit();
  return NULL;
}

RUN_TESTS(all_tests)
