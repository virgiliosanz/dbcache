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

        size_t minutes = 2;
        size_t n       = 30;

        double hit_ratio = reporting_hit_ratio(r, minutes * 60);
        trace("hit ratio: %7.2f%%", hit_ratio * 100);

        size_t qps = reporting_queries_per_sec(r, minutes * 60);
        trace("Queries per sec: %zd", qps);

        redisReply *reply = 0;

        reply = reporting_hit_and_miss(r, minutes * 60, n);
        debug("hit_and_miss");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_requests_by_fingerprints(r, minutes * 60, n);
        debug("requests_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_cache_by_fingerprints(r, minutes * 60, n);
        debug("cache_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_timings_by_fingerprints(r, minutes * 60, n);
        debug("timings_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_cache_by_action(r, minutes * 60, n);
        debug("cache_by_action");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_by_ips(r, minutes * 60, n);
        debug("reporting_by_ips");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_by_sql(r, minutes * 60, n);
        debug("reporting_by_sql");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        return 0;
}

char *test_reporting_1(void)
{
        size_t minutes = 2;
        size_t n       = 1;

        redisReply *reply = 0;

        reply = reporting_hit_and_miss(r, minutes * 60, n);
        debug("hit_and_miss");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_requests_by_fingerprints(r, minutes * 60, n);
        debug("requests_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_cache_by_fingerprints(r, minutes * 60, n);
        debug("cache_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_timings_by_fingerprints(r, minutes * 60, n);
        debug("timings_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_cache_by_action(r, minutes * 60, n);
        debug("cache_by_action");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_by_ips(r, minutes * 60, n);
        debug("reporting_by_ips");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_by_sql(r, minutes * 60, n);
        debug("reporting_by_sql");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        return 0;
}

char *test_reporting_2(void)
{
        size_t minutes = 2;
        size_t n       = 1;

        redisReply *reply = 0;

        reply = reporting_misses_by_fingerprints(r, minutes * 60, n);
        debug("misses_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_hits_by_fingerprints(r, minutes * 60, n);
        debug("hits_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_cached_by_fingerprints(r, minutes * 60, n);
        debug("cached_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        reply = reporting_cleans_by_fingerprints(r, minutes * 60, n);
        debug("cleans_by_fingerprints");
        // redis_trace_reply(reply, 0);
        freeReplyObject(reply);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_init);
        mu_run_test(test_reporting);
        mu_run_test(test_reporting_1);
        mu_run_test(test_reporting_2);

        trace("freeing memory");

        redis_free(r);
        conf_free(cfg);

        return NULL;
}

RUN_TESTS(all_tests)
