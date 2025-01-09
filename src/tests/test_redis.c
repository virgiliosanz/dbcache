#include "config_tests.h"
#include "sds.h"
#include <core/minunit.h>
#include <hiredis.h>
#include <pg_query.h>
#include <stdint.h>
#include <string.h>
#include <sys/time.h>

static redisContext *c;

char *test_newconnection(void)
{
    const static struct timeval timeout = {1, 500000}; // 1.5 seconds

    c = redisConnectWithTimeout("127.0.0.1", 6379, timeout);
    mu_assert(c != NULL, "Cannot connect to redis");
    mu_assert(!c->err, "Error connecting to redis: %s", c->errstr);

    /* AUTH [username] password */
    /* redisReply *reply; */
    /* reply = redisCommand(c, "auth %s %s", "username", "password"); */
    /* mu_assert(reply != NULL, "%s", c->errstr); */
    /* freeReplyObject(reply); */

    /* AUTH password */
    /* redisReply *reply; */
    /* reply = redisCommand(c, "auth %s", "password"); */
    /* mu_assert(reply != NULL, "%s", c->errstr); */
    /* freeReplyObject(reply); */

    redisReply *reply;
    reply = redisCommand(c, "flushall");
    mu_assert(reply != NULL, "%s", c->errstr);
    freeReplyObject(reply);

    return 0;
}

char *test_pingredis(void)
{
    redisReply *reply;
    reply = redisCommand(c, "PING");
    mu_assert(reply != NULL, "%s", c->errstr);
    debug("PING: '%s'", reply->str);
    mu_assert(
        strcmp("PONG", reply->str) == 0, "error doing ping = '%s'", reply->str);
    freeReplyObject(reply);
    return 0;
}

char *test_info(void)
{
    redisReply *reply;
    reply = redisCommand(c, "CLIENT INFO");
    mu_assert(reply != NULL, "%s", c->errstr);
    debug("info = '%s'", reply->str);
    freeReplyObject(reply);

    reply = redisCommand(c, "CLIENT GETNAME");
    mu_assert(reply != NULL, "%s", c->errstr);
    debug("getname = '%s'", reply->str);
    freeReplyObject(reply);

    return 0;
}

char *test_setget(void)
{
    redisReply *reply;

    reply = redisCommand(c, "SET %s %s", "foo", "bar");
    mu_assert(reply != NULL, "%s", c->errstr);
    freeReplyObject(reply);

    reply = redisCommand(c, "EXISTS %s", "foo");
    mu_assert(reply != NULL, "%s", c->errstr);
    debug("Key exists: %lld", reply->integer);
    mu_assert(reply->integer == 1, "value = %lld", reply->integer);
    freeReplyObject(reply);

    reply = redisCommand(c, "GET %s", "foo");
    mu_assert(reply != NULL, "%s", c->errstr);
    debug("GET = '%s'", reply->str);
    mu_assert(
        strcmp("bar", reply->str) == 0, "error getting foo = '%s'", reply->str);
    freeReplyObject(reply);

    reply = redisCommand(c, "GET %s", "--non-existing-key--");
    debug("len %zu: %s ", reply->len, reply->str);
    mu_assert(reply != NULL, "%s", c->errstr);
    mu_assert(reply != NULL, "Should not be null. Even on a non existing key");
    mu_assert(reply->str == NULL, "Should be null");
    mu_assert(reply->len == 0, "Should be 0");
    freeReplyObject(reply);

    reply = redisCommand(c, "EXISTS %s", "--non-existing-key--");
    mu_assert(reply != NULL, "%s", c->errstr);
    debug("Key exists: %lld", reply->integer);
    mu_assert(reply->integer == 0, "value = %lld", reply->integer);
    freeReplyObject(reply);

    return 0;
}

char *test_hash(void)
{
    redisReply              *reply;
    PgQueryFingerprintResult fingerprint_res;
    PgQueryNormalizeResult   normalize_res;
    test_queries_t          *q = test_queries;
    while (q->query != 0) {
        fingerprint_res = pg_query_fingerprint(q->query);
        mu_assert(!fingerprint_res.error,
                  "error: %s at %d",
                  fingerprint_res.error->message,
                  fingerprint_res.error->cursorpos);
        log_info("fingerprint_query: '%s'", fingerprint_res.fingerprint_str);

        normalize_res = pg_query_normalize(q->query);
        mu_assert(!normalize_res.error,
                  "error: %s at %d",
                  normalize_res.error->message,
                  normalize_res.error->cursorpos);
        log_info("normalized_query: '%s'", normalize_res.normalized_query);

        reply = redisCommand(
            c,
            "HSET dbcache:query:%s:info table %s "
            "normalized_id %s query %b normalized %b",
            fingerprint_res.fingerprint_str, // this should be my key
                                             // not the normlized one...
            q->tables[0],
            fingerprint_res.fingerprint_str,
            q->query,
            strlen(q->query),
            normalize_res.normalized_query,
            strlen(normalize_res.normalized_query));

        mu_assert(reply != NULL, "%s", c->errstr);

        pg_query_free_normalize_result(normalize_res);
        pg_query_free_fingerprint_result(fingerprint_res);
        freeReplyObject(reply);
        q++;
    }

    q = test_queries;
    while (q->query != 0) {
        fingerprint_res = pg_query_fingerprint(q->query);
        mu_assert(!fingerprint_res.error,
                  "error: %s at %d",
                  fingerprint_res.error->message,
                  fingerprint_res.error->cursorpos);
        log_info("fingerprint_query: '%s'", fingerprint_res.fingerprint_str);

        reply = redisCommand(c,
                             "HGETALL dbcache:query:%s:info",
                             fingerprint_res.fingerprint_str);
        mu_assert(reply != NULL, "%s", c->errstr);
        mu_assert(reply->type == REDIS_REPLY_ARRAY,
                  "should be type array -> %d",
                  reply->type);

        for (int i = 0; i < reply->elements; i = i + 2) {
            debug(
                "%s = %s", reply->element[i]->str, reply->element[i + 1]->str);
            if (strcmp(reply->element[i]->str, "query") == 0) {
                mu_assert(strcmp(reply->element[i + 1]->str, q->query) == 0,
                          "queries differ");
            }
            if (strcmp(reply->element[i]->str, "table") == 0) {
                mu_assert(strcmp(reply->element[i + 1]->str, q->tables[0]) == 0,
                          "table differ");
            }
        }
        freeReplyObject(reply);

        pg_query_free_fingerprint_result(fingerprint_res);
        q++;
    }

    return 0;
}
char *test_timeseries(void)
{
    const static size_t one_month = 6220800000; // 30 * 24 * 60 * 60 * 100

    redisReply              *reply;
    test_queries_t          *test_query = test_queries;
    PgQueryFingerprintResult result;
    char                    *query_id;

    const static char *create_fmt =
        "TS.CREATE dbcache:query:%s:%s RETENTION %d "
        "DUPLICATE_POLICY SUM LABELS query_id %s action %s";

    const static char *incr_fmt = "TS.INCRBY dbcache:query:%s:%s 1";

    char *actions[] = {"hit", "miss", "misstime", 0};

    while (test_query->query != 0) {

        result = pg_query_fingerprint(test_query->query);
        mu_assert(!result.error,
                  "error: %s at %d",
                  result.error->message,
                  result.error->cursorpos);

        log_info("fingerprint_query: '%s'", result.fingerprint_str);
        query_id = result.fingerprint_str;

        char *action;
        for (int i = 0; actions[i] != 0; i++) {
            action = actions[i];
            /* reply = redisCommand(c, cmd); */
            reply = redisCommand(
                c, create_fmt, query_id, action, one_month, query_id, action);
            mu_assert(reply != NULL,
                      "Error creating miss timeseries for query_id = %s action "
                      "= %s: %s",
                      query_id,
                      action,
                      c->errstr);
            freeReplyObject(reply);

            reply = redisCommand(c, incr_fmt, query_id, action);
            mu_assert(reply != NULL,
                      "Error creating miss timeseries for query_id = %s action "
                      "= %s: %s",
                      query_id,
                      action,
                      c->errstr);
            freeReplyObject(reply);
        }
        pg_query_free_fingerprint_result(result);
        test_query++;
    }

    return 0;
}
char *test_streams(void) { return 0; }

char *test_closeconnection(void)
{
    redisFree(c);
    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_newconnection);
    mu_run_test(test_pingredis);
    mu_run_test(test_info);
    mu_run_test(test_setget);
    mu_run_test(test_hash);
    mu_run_test(test_timeseries);
    mu_run_test(test_streams);
    mu_run_test(test_closeconnection);

    return NULL;
}

RUN_TESTS(all_tests)
