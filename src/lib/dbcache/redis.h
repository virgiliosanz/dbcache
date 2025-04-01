#pragma once

#include <hiredis.h>

#include <dbcache/config.h>

redisContext *redis_new(const conf_redis_s *cfg);

#define REDIS_RUNCHECK(r, redis, cmd, ...)                                     \
        trace("[REDIS] " #cmd, __VA_ARGS__);                                   \
        r = redisCommand(redis, cmd, __VA_ARGS__);                             \
        warn_if(NULL == r || REDIS_REPLY_ERROR == r->type,                     \
                "'" cmd "': %s",                                               \
                __VA_ARGS__,                                                   \
                redis->errstr)
