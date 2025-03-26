#undef NDEBUG
#include <hiredis.h>

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <core/minunit.h>

#include <dbcache/observability.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>

#include "config_tests.h"

char             *lua_file = "etc/test/test_db.lua";
config_s         *cfg      = 0;
redis_instance_s *inst     = 0;

int rand_v(int min, int max)
{
        return min + (int)(rand() / (double)(RAND_MAX + 1.0) * (max - min + 1));
}

char *test_start(void)
{
        cfg = conf_load(lua_file);
        mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

        inst = redis_pool_create(&cfg->redis);
        mu_assert(inst,
                  "Error conecting to redis %s:%d",
                  cfg->redis.host,
                  cfg->redis.port);

        redis_socket_s *sock = redis_get_socket(inst);
        mu_assert(sock, "Unable to get redis socket");

        redisReply *r = redis_command(sock, inst, "flushall");
        mu_assert(r, "redis error: %s", redis_errstr(sock));

        freeReplyObject(r);
        redis_release_socket(inst, sock);
        return 0;
}

char *test_add_events(void)
{
        query_info_s    *qi;
        observability_s *obs        = observability_new(cfg, inst);
        test_queries_s  *test_query = test_queries;

        qi = query_info_alloc();
        mu_assert(qi, "no memory");

        srand(time(NULL));
        while (test_query->query != 0) {
                query_parse(qi, test_query->query);
                observability_trace(obs, qi, rand() % 2, rand_v(50, 300));

                observability_cached_query(obs, qi);
                test_query++;
        }

        observability_cleaned_by(obs, "table", "users");
        observability_cleaned_by(obs, "fingerprint", qi->fingerprint);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_start);
        mu_run_test(test_add_events);

        return NULL;
}

RUN_TESTS(all_tests)
