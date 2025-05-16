#undef NDEBUG
#include <minunit.h>

#include <stdlib.h>
#include <time.h>

#include <async.h>
#include <hiredis.h>
#include <pg_query.h>

#include <event2/event.h>

#include <redis.h>

#include <config.h>
#include <query.h>
#include <redis.h>

#include "config_tests.h"

char              *lua_file = "etc/test/test_db.lua";
config_s          *cfg      = 0;
struct event_base *base     = 0;
redis_s           *r        = 0;

int rand_v(int min, int max)
{
        return min + (int)(rand() / (double)(RAND_MAX + 1.0) * (max - min + 1));
}

char *test_start(void)
{
        cfg = conf_load(lua_file);
        mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

        base = event_base_new();

        r = redis_async_alloc(&cfg->redis, base);
        mu_assert(r, "Unable to get redis socket");

        redisAsyncCommand(r->ac, NULL, NULL, "flushall");

        return 0;
}

char *test_add_events(void)
{
        query_s *qi                = 0;
        r                          = redis_async_alloc(&cfg->redis, base);
        test_queries_s *test_query = test_queries;

        qi = query_alloc();
        mu_assert(qi, "no memory");

        srand(time(NULL));
        while (test_query->query != 0) {
                query_parse(qi, test_query->query, NULL);

                monitor_trace(r, qi, rand() % 2, rand_v(50, 300), "127.0.0.1");
                monitor_cached(r, qi->fingerprint);

                test_query++;
        }

        monitor_cleaned(r, qi->fingerprint, 50);

        query_free(qi);

        return 0;
}

static void close_cb(redisAsyncContext *c, void *r, void *privdata)
{
        redis_s *redis = privdata;

        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s\n", c->errstr);
                return;
        } else {
                trace("reply: %s\n", reply->str);
        }

        redis_free(redis);
}

char *test_end(void)
{
        redisAsyncCommand(r->ac, close_cb, r, "ping");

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
        redis_free(r);
        event_base_free(base);

        pg_query_exit();
        return NULL;
}

RUN_TESTS(all_tests)
