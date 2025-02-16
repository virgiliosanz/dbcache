#include <core/dbg.h>
#include <core/memory.h>
#include <dbcache/cache.h>
#include <net.h> /* hiredis net.h */
#include <pthread.h>
#include <sys/time.h>

/* #ifdef __STDC_NO_THREADS__ */
/* #error I need threads to build this program! */
/* #endif */

cache_t *cache_new(config_t *cfg)
{
    redisReply   *reply = 0;
    redisContext *ctxt  = 0;
    cache_t      *cache = 0;

    check(cfg, "Config is empty");

    debug("New redis connection: %s:%d", cfg->redis.host, cfg->redis.port);
    ctxt = redisConnect(cfg->redis.host, cfg->redis.port);
    check(ctxt != NULL, "Cannot connect to redis");
    check(!ctxt->err, "Error connecting to redis: %s", ctxt->errstr);

    /* timeout comes in miliseconds */
    struct timeval timeout = {.tv_sec  = 0,
                              .tv_usec = cfg->redis.timeout * 1000};
    if (cfg->redis.timeout > 0) {
        int r = redisContextSetTimeout(ctxt, timeout);
        if (r != REDIS_OK) {
            log_warn("could not set redis command timout: %s", ctxt->errstr);
        }
    }

    debug("Creting cache object and test connection to redis");
    cache = ALLOC_INIT(cache_t,
                       {.c           = ctxt,
                        .prefix      = sdsnew(cfg->cache.key_prefix),
                        .default_ttl = cfg->cache.default_ttl});
    check_mem(cache);

    if (cfg->redis.password && sdslen(cfg->redis.password) != 0) {
        if (cfg->redis.username && sdslen(cfg->redis.username) != 0) {
            reply = redisCommand(
                ctxt, "auth %s %s", cfg->redis.username, cfg->redis.password);
        } else {
            reply = redisCommand(ctxt, "auth %s", cfg->redis.password);
        }
        check((reply == REDIS_OK) || (strncmp("OK", reply->str, 2) == 0),
              "User password invalid for %s:%d with %s/%s: %s",
              cfg->redis.host,
              cfg->redis.port,
              cfg->redis.username,
              cfg->redis.password,
              ctxt->errstr);

        freeReplyObject(reply);
    }

    //    cache->lua     = cfg->lua;
    //    cache->lua_cbs = &cfg->callbacks;

    return cache;

error:
    cache_free(cache);
    return NULL;
}

void cache_free(cache_t *cache)
{
    if (!cache) return;

    if (cache->c) redisFree(cache->c);
    sdsfree(cache->prefix);
    ALLOC_FREE(cache);
}
