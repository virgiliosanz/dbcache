#include <core/minunit.h>
#include <hiredis.h>
#include <stdint.h>
#include <string.h>

redisContext *redis;

char *test_newconnection(void)
{
    redis = redisConnect("127.0.0.1", 6379);
    mu_assert(redis != NULL, "Cannot connect to redis");
    mu_assert(!redis->err, "Error connecting to redis: %s", redis->errstr);

    return 0;
}

char *test_pingredis(void)
{
    redisReply *reply;
    reply = redisCommand(redis, "PING");
    debug("PING: '%s'", reply->str);
    mu_assert(
        strcmp("PONG", reply->str) == 0, "error doing ping = '%s'", reply->str);
    freeReplyObject(reply);
    return 0;
}

char *test_setget(void)
{
    redisReply *reply;

    reply = redisCommand(redis, "SET %s %s", "foo", "bar");
    freeReplyObject(reply);

    reply = redisCommand(redis, "GET %s", "foo");
    debug(" GET = '%s'", reply->str);
    mu_assert(
        strcmp("bar", reply->str) == 0, "error getting foo = '%s'", reply->str);
    freeReplyObject(reply);

    return 0;
}

char *test_getnokey(void)
{
    redisReply *reply;

    reply = redisCommand(redis, "GET %s", "--non-existing-key--");
    mu_assert(reply != NULL, "Should not be null. Even on a non existing key");
    debug("Non existing key: '%s'", reply->str);
    mu_assert(strcmp("", reply->str) == 0,
              "error getting non existing key = '%s'",
              reply->str);
    freeReplyObject(reply);

    return 0;
}

char *test_closeconnection(void)
{
    redisFree(redis);
    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_newconnection);
    mu_run_test(test_pingredis);
    mu_run_test(test_setget);
    mu_run_test(test_getnokey);
    mu_run_test(test_closeconnection);

    return NULL;
}

RUN_TESTS(all_tests)
