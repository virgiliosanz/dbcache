#undef NDBUG
#include <core/minunit.h>
#include <dbcache/cache.h>
#include <dbcache/config.h>

config_t cfg;

void init_local_conf(void);
void init_remote_conf(void);
void init_badpass_conf(void);

char *check_connection(void)
{
    cache_t *cache;
    debug("connecting to %s:%d", cfg.redis.host, cfg.redis.port);
    cache = cache_new(&cfg);
    mu_assert(cache,
              "cannot connect to local redis %s:%d",
              cfg.redis.host,
              cfg.redis.port);

    redisReply *reply = redisCommand(cache->c, "ping");
    mu_assert(reply != REDIS_OK, "error doing ping: %s", cache->c->errstr);
    debug("ping: %s", reply->str);
    freeReplyObject(reply);
    cache_free(cache);

    return 0;
}

char *test_connect(void)
{
    char *r;

    init_local_conf();
    r = check_connection();
    mu_assert(r == NULL, "%s", r);

    /* init_remote_conf(); */
    /* r = check_connection(); */
    /* mu_assert(r == NULL, "%s", r); */
    /**/
    /* init_badpass_conf(); */
    /* r = check_connection(); */
    /* mu_assert(r == NULL, "%s", r); */

    return 0;
}

char *all_tests(void)
{
    cfg.redis.host        = sdsnew("host");
    cfg.cache.key_prefix  = sdsnew("dbcache:db1");
    cfg.redis.timeout     = 200;
    cfg.cache.default_ttl = 24 * 60 * 60; // 1 día
    cfg.redis.username    = sdsnew("");
    cfg.redis.password    = sdsnew("");

    mu_suite_start();
    mu_run_test(test_connect);

    sdsfree(cfg.cache.key_prefix);
    sdsfree(cfg.redis.username);
    sdsfree(cfg.redis.password);

    return NULL;
}

RUN_TESTS(all_tests)

void init_local_conf(void)
{
    cfg.redis.host = sdscpy(cfg.redis.host, "127.0.0.1");
    cfg.redis.port = 6379;
}

void init_remote_conf(void)
{

    cfg.redis.host =
        sdscpy(cfg.redis.host,
               "redis-17446.c295.ap-southeast-1-1.ec2.redns.redis-cloud.com");
    cfg.redis.port     = 17446;
    cfg.redis.username = sdscpy(cfg.redis.username, "default");
    cfg.redis.password =
        sdscpy(cfg.redis.password, "KY9y8uKSgs1hZnxaiuVNEAKy1fATWMWm");
}

void init_badpass_conf(void)
{
    cfg.redis.host =
        sdscpy(cfg.redis.host,
               "redis-17446.c295.ap-southeast-1-1.ec2.redns.redis-cloud.com");
    cfg.redis.port     = 17446;
    cfg.redis.username = sdscpy(cfg.redis.username, "default");
    cfg.redis.password = sdscpy(cfg.redis.password, "baddpass");
}
