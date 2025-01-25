#undef NDBUG
#include <core/minunit.h>
#include <dbcache/cache.h>
#include <dbcache/config.h>

conf_entry_t conf;

void init_local_conf(void);
void init_remote_conf(void);
void init_badpass_conf(void);

char *check_connection(void)
{
    cache_t *cache;
    debug("connecting to %s:%d", conf.redis.host, conf.redis.port);
    cache = cache_new(&conf);
    mu_assert(cache,
              "cannot connect to local redis %s:%d",
              conf.redis.host,
              conf.redis.port);

    redisReply *reply = redisCommand(cache->c, "ping");
    mu_assert(reply != REDIS_OK, "error doing ping: %s", cache->c->errstr);
    debug("ping: %s", reply->str);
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
    conf.key               = sdsnew("test");
    conf.redis.host        = sdsnew("host");
    conf.cache.key_prefix  = "dbcache:db1";
    conf.redis.timeout     = 200;
    conf.cache.default_ttl = 24 * 60 * 60; // 1 día
    conf.redis.username    = sdsnew("");
    conf.redis.password    = sdsnew("");

    mu_suite_start();
    mu_run_test(test_connect);
    return NULL;
}

RUN_TESTS(all_tests)

void init_local_conf(void)
{
    conf.redis.host = sdscpy(conf.redis.host, "127.0.0.1");
    conf.redis.port = 6379;
}

void init_remote_conf(void)
{

    conf.redis.host =
        sdscpy(conf.redis.host,
               "redis-17446.c295.ap-southeast-1-1.ec2.redns.redis-cloud.com");
    conf.redis.port     = 17446;
    conf.redis.username = sdscpy(conf.redis.username, "default");
    conf.redis.password =
        sdscpy(conf.redis.password, "KY9y8uKSgs1hZnxaiuVNEAKy1fATWMWm");
}

void init_badpass_conf(void)
{
    conf.redis.host =
        sdscpy(conf.redis.host,
               "redis-17446.c295.ap-southeast-1-1.ec2.redns.redis-cloud.com");
    conf.redis.port     = 17446;
    conf.redis.username = sdscpy(conf.redis.username, "default");
    conf.redis.password = sdscpy(conf.redis.password, "baddpass");
}
