#include <core/dbg.h>
#include <core/memory.h>
#include <dbcache/cache.h>
#include <net.h> /* hiredis net.h */
#include <pthread.h>
#include <sys/time.h>

#ifdef __STDC_NO_THREADS__
#error I need threads to build this program!
#endif

cache_t *cache_new(const conf_entry_t *conf)
{
    redisReply   *reply = 0;
    redisContext *ctxt  = 0;
    cache_t      *cache = 0;

    ctxt = redisConnect(conf->redis.host, conf->redis.port);
    check(ctxt != NULL, "Cannot connect to redis");
    check(!ctxt->err, "Error connecting to redis: %s", ctxt->errstr);

    /* timeout comes in miliseconds */
    struct timeval timeout = {.tv_sec  = 0,
                              .tv_usec = conf->redis.timeout * 1000};
    if (conf->redis.timeout > 0) {
        int r = redisContextSetTimeout(ctxt, timeout);
        if (r != REDIS_OK) {
            log_warn("could not set redis command timout: %s", ctxt->errstr);
        }
    }

    cache = ALLOC_INIT(cache_t,
                       {.c           = ctxt,
                        .prefix      = sdsdup(conf->cache.key_prefix),
                        .default_ttl = conf->cache.default_ttl});
    check_mem(cache);

    if (sdslen(conf->redis.password) != 0) {
        if ((sdslen(conf->redis.username) != 0)) {
            reply = redisCommand(
                ctxt, "auth %s %s", conf->redis.username, conf->redis.password);
        } else {
            reply = redisCommand(ctxt, "auth %s", conf->redis.password);
        }
        check((reply == REDIS_OK) || (strncmp("OK", reply->str, 2) == 0),
              "User password invalid for %s:%d with %s/%s: %s",
              conf->redis.host,
              conf->redis.port,
              conf->redis.username,
              conf->redis.password,
              ctxt->errstr);

        freeReplyObject(reply);
    }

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
