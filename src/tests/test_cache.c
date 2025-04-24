#undef NDEBUG
#include <core/minunit.h>

#include <hiredis.h>
#include <pg_query.h>
#include <string.h>

#include <async.h>
#include <hiredis.h>

#include <event2/event.h>

#include <core/string.h>

#include <common/redis.h>

#include <proxy/cache.h>
#include <proxy/query.h>

#include "config_tests.h"

char              *lua_file = "etc/test/test_db.lua";
config_s          *cfg      = 0;
redisAsyncContext *redis    = 0;
struct event_base *base     = 0;
cache_s           *cache    = 0;

static void cache_load_cb(redisAsyncContext *c, void *r, void *privdata)
{
        (void)privdata;
        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s\n", c->errstr);
                return;
        }

        debug("[CACHE CB] resp (%zu): %s", reply->len, reply->str);
}

static void debug_commands_cb(redisAsyncContext *c, void *r, void *d)
{
        (void)d;
        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s", c->errstr);
                return;
        }
        trace("[REDIS ASYC] callback reply: %s", reply->str);
}

char *test_init(void)
{
        cfg = conf_load(lua_file);
        mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

        base = event_base_new();

        redis = redis_async_alloc(&cfg->redis, base);
        mu_assert(redis, "creating redis pool");

        redisAsyncCommand(redis, debug_commands_cb, NULL, "flushall");

        return 0;
}

char *test_cache(void)
{
        query_s *qi = query_alloc();
        mu_assert(qi, "cannot initizale query_info");
        size_t  n   = 5;
        size_t  len = 1024;
        char    s[len + 1];
        ssize_t r = 0;

        cache = cache_alloc(cfg->redis.key_prefix, redis);
        mu_assert(cache, "creating cache");

        dynamic_string_s *stream = ds_alloc(100);
        for (size_t i = 0; i < n; i++) {
                for (size_t j = 0; j < len; j++) {
                        s[j] = (j % 2) ? 'a' + i : '.';
                }
                s[len] = 0;

                r = ds_strncat(stream, s, len);
                mu_assert(r > 0, "error adding string to list");
        }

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

                cache_store_query(cache, qi, stream, 0.5, 30, NULL);
                cache_store_fingerprint(cache, qi);

                cache_load(cache, qi, cache_load_cb, NULL);
                cache_clean_query(cache, qi, NULL);

                cache_store_query(cache, qi, stream, 0.5, 30, NULL);
                cache_clean_for_fingerprint(cache, qi->fingerprint, NULL);
                cache_store_fingerprint(cache, qi);

                cache_store_query(cache, qi, stream, 0.5, 30, NULL);

                if (dsa_len(qi->tables) > 0) {
                        cache_clean_for_table(
                                cache, dsa_string_get(qi->tables, 0), NULL);
                }

                cache_store_query(cache, qi, stream, 0.5, 0, NULL);
        }

        ds_free(stream);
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

        mu_run_test(test_init);
        mu_run_test(test_cache);
        mu_run_test(test_end);

        event_base_dispatch(base);

        cache_free(cache);
        conf_free(cfg);
        event_base_free(base);

        pg_query_exit();
        return NULL;
}

RUN_TESTS(all_tests)
