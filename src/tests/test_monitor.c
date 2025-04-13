#undef NDEBUG

#include <stdlib.h>
#include <time.h>

#include <async.h>
#include <hiredis.h>
#include <pg_query.h>

#include <event2/event.h>

#include <core/minunit.h>

#include <dbcache/monitor.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>

#include "config_tests.h"

char              *lua_file = "etc/test/test_db.lua";
config_s          *cfg      = 0;
redisAsyncContext *redis    = 0;
struct event_base *base     = 0;
monitor_s         *mon      = 0;

int rand_v(int min, int max)
{
        return min + (int)(rand() / (double)(RAND_MAX + 1.0) * (max - min + 1));
}

char *test_start(void)
{
        cfg = conf_load(lua_file);
        mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

        base = event_base_new();

        redis = redis_async_new(&cfg->redis, base);
        mu_assert(redis, "Unable to get redis socket");

        redisAsyncCommand(redis, NULL, NULL, "flushall");

        return 0;
}

char *test_add_events(void)
{
        query_s *qi                = 0;
        mon                        = monitor_new(cfg->redis.key_prefix, redis);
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

        query_free(qi);

        return 0;
}

static void closeConnectionCallback(redisAsyncContext *c, void *r,
                                    void *privdata)
{
        (void)privdata;

        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s\n", c->errstr);
                return;
        }
        trace("reply: %s\n", reply->str);

        redisAsyncDisconnect(c);
}

char *test_end(void)
{
        redisAsyncCommand(redis, closeConnectionCallback, 0, "ping");

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_start);
        mu_run_test(test_add_events);
        mu_run_test(test_end);

        event_base_dispatch(base);

        conf_free(cfg);
        monitor_free(mon);
        event_base_free(base);

        pg_query_exit();
        return NULL;
}

RUN_TESTS(all_tests)
