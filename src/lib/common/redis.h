#pragma once

#include <common/config.h>

typedef struct redisContext      redisContext;
typedef struct redisAsyncContext redisAsyncContext;
struct event_base;

redisContext      *redis_alloc(const conf_redis_s *cfg);
redisAsyncContext *redis_async_alloc(const conf_redis_s *cfg,
                                     struct event_base  *base);
void               redis_default_cb(redisAsyncContext *c, void *r, void *data);

#define REDIS_RUNCHECK(r, redis, cmd, ...)                                  \
        trace("[REDIS] " #cmd, __VA_ARGS__);                                \
        r = redisCommand(redis, cmd, __VA_ARGS__);                          \
        warn_if(NULL == r || REDIS_REPLY_ERROR == r->type, "'" cmd "': %s", \
                __VA_ARGS__, redis->errstr)

#define REDIS_ASYNC_RUNCHECK(redis, callback, callback_data, cmd, ...) \
        trace("[REDIS ASYNC] " #cmd, __VA_ARGS__);                     \
        redisAsyncCommand(redis, callback, callback_data, cmd, __VA_ARGS__);
