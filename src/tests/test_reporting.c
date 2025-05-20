#undef NDEBUG
#include <minunit.h>

#include <hiredis.h>
#include <pg_query.h>
#include <string.h>

#include <async.h>
#include <hiredis.h>

#include <config.h>
#include <dstrings.h>
#include <query.h>
#include <redis.h>

char              *lua_file = "etc/test/test_db.lua";
config_s          *cfg      = 0;
struct event_base *base     = 0;
redis_s           *r        = 0;

char *test_init(void)
{
        cfg = conf_load(lua_file);
        mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

        strcpy(cfg->redis.key_prefix, "dbc:pgsql");

        r = redis_alloc(&cfg->redis);
        mu_assert(r, "creating redis connection");

        return 0;
}

char *test_reporting(void)
{
        size_t conns = reporting_connections(r);
        trace("Connections: %zd", conns);

        size_t minutes = 5;

        double hit_ratio = reporting_hit_ratio(r, minutes * 60);
        trace("hit ratio: %7.2f%%", hit_ratio * 100);

        size_t qps = reporting_queries_per_sec(r, minutes * 60);
        trace("Queries per sec: %zd", qps);

        redisReply *reply = 0;

        reply = reporting_hit_and_miss(r, minutes * 60, 20);
        freeReplyObject(reply);
        reply = reporting_by_fingerprints(r, minutes * 60, 20);
        freeReplyObject(reply);
        reply = reporting_saves_and_cleans(r, minutes * 60, 20);
        freeReplyObject(reply);
        reply = reporting_by_ips(r, minutes * 60, 20);
        freeReplyObject(reply);
        reply = reporting_by_sql(r, minutes * 60, 20);
        freeReplyObject(reply);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_init);
        mu_run_test(test_reporting);

        trace("freeing memory");

        redis_free(r);
        conf_free(cfg);

        return NULL;
}

RUN_TESTS(all_tests)
