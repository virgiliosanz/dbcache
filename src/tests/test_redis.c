#undef NDEBUG

#include <pthread.h>
#include <read.h>
#include <sds.h>
#include <stdint.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#include <hiredis.h>
#include <pg_query.h>

#include <core/minunit.h>

#include "config_tests.h"

/* #ifdef __STDC_NO_THREADS__ */
/* #error I need threads to build this program! */
/* #endif */

static redisContext *c;

char *test_newconnection(void)
{
        static const struct timeval timeout = {1, 500000}; // 1.5 seconds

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
        trace("PING: '%s'", reply->str);
        mu_assert(strcmp("PONG", reply->str) == 0,
                  "error doing ping = '%s'",
                  reply->str);
        freeReplyObject(reply);
        return 0;
}

char *test_info(void)
{
        redisReply *reply;
        reply = redisCommand(c, "CLIENT INFO");
        mu_assert(reply != NULL, "%s", c->errstr);
        trace("info = '%s'", reply->str);
        freeReplyObject(reply);

        reply = redisCommand(c, "CLIENT GETNAME");
        mu_assert(reply != NULL, "%s", c->errstr);
        trace("getname = '%s'", reply->str);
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
        trace("Key exists: %lld", reply->integer);
        mu_assert(reply->integer == 1, "value = %lld", reply->integer);
        freeReplyObject(reply);

        reply = redisCommand(c, "GET %s", "foo");
        mu_assert(reply != NULL, "%s", c->errstr);
        trace("GET = '%s'", reply->str);
        mu_assert(strcmp("bar", reply->str) == 0,
                  "error getting foo = '%s'",
                  reply->str);
        freeReplyObject(reply);

        reply = redisCommand(c, "GET %s", "--non-existing-key--");
        trace("len %zu: %s ", reply->len, reply->str);
        mu_assert(reply != NULL, "%s", c->errstr);
        mu_assert(reply != NULL,
                  "Should not be null. Even on a non existing key");
        mu_assert(reply->str == NULL, "Should be null");
        mu_assert(reply->len == 0, "Should be 0");
        freeReplyObject(reply);

        reply = redisCommand(c, "EXISTS %s", "--non-existing-key--");
        mu_assert(reply != NULL, "%s", c->errstr);
        trace("Key exists: %lld", reply->integer);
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
                info("fingerprint_query: '%s'",
                     fingerprint_res.fingerprint_str);

                if (q->tables[0] != 0) {
                        normalize_res = pg_query_normalize(q->query);
                        mu_assert(!normalize_res.error,
                                  "error: %s at %d",
                                  normalize_res.error->message,
                                  normalize_res.error->cursorpos);
                        info("normalized_query: '%s'",
                             normalize_res.normalized_query);

                        reply = redisCommand(
                            c,
                            "HSET dbcache:query:%s:info table %s "
                            "normalized_id %s query %b normalized %b",
                            fingerprint_res
                                .fingerprint_str, // this should be my key
                            // not the normlized one...
                            q->tables[0],
                            fingerprint_res.fingerprint_str,
                            q->query,
                            strlen(q->query),
                            normalize_res.normalized_query,
                            strlen(normalize_res.normalized_query));

                        mu_assert(reply != NULL, "%s", c->errstr);
                        freeReplyObject(reply);

                        pg_query_free_normalize_result(normalize_res);
                }
                pg_query_free_fingerprint_result(fingerprint_res);
                q++;
        }

        q = test_queries;
        while (q->query != 0) {
                fingerprint_res = pg_query_fingerprint(q->query);
                mu_assert(!fingerprint_res.error,
                          "error: %s at %d",
                          fingerprint_res.error->message,
                          fingerprint_res.error->cursorpos);
                info("fingerprint_query: '%s'",
                     fingerprint_res.fingerprint_str);

                reply = redisCommand(c,
                                     "HGETALL dbcache:query:%s:info",
                                     fingerprint_res.fingerprint_str);
                mu_assert(reply != NULL, "%s", c->errstr);
                mu_assert(reply->type == REDIS_REPLY_ARRAY,
                          "should be type array -> %d",
                          reply->type);

                for (size_t i = 0; i < reply->elements; i = i + 2) {
                        trace("HGETALL: %s = %s",
                              reply->element[i]->str,
                              reply->element[i + 1]->str);
                        if (strcmp(reply->element[i]->str, "query") == 0) {
                                mu_assert(strcmp(reply->element[i + 1]->str,
                                                 q->query) == 0,
                                          "queries differ");
                        }
                        if (strcmp(reply->element[i]->str, "table") == 0) {
                                mu_assert(strcmp(reply->element[i + 1]->str,
                                                 q->tables[0]) == 0,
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
        static const size_t one_month = 6220800000; // 30 * 24 * 60 * 60 * 100

        redisReply              *reply;
        test_queries_t          *test_query = test_queries;
        PgQueryFingerprintResult result;
        char                    *query_id;

        static const char *create_fmt =
            "TS.CREATE dbcache:query:%s:%s RETENTION %d "
            "DUPLICATE_POLICY SUM LABELS query_id %s action %s";

        static const char *incr_fmt = "TS.INCRBY dbcache:query:%s:%s 1";

        char *actions[] = {"hit", "miss", "misstime", 0};

        while (test_query->query != 0) {
                result = pg_query_fingerprint(test_query->query);
                mu_assert(!result.error,
                          "error: %s at %d",
                          result.error->message,
                          result.error->cursorpos);

                info("fingerprint_query: '%s'", result.fingerprint_str);
                query_id = result.fingerprint_str;

                char *action;
                for (int i = 0; actions[i] != 0; i++) {
                        action = actions[i];
                        /* reply = redisCommand(c, cmd); */
                        reply = redisCommand(c,
                                             create_fmt,
                                             query_id,
                                             action,
                                             one_month,
                                             query_id,
                                             action);
                        mu_assert(reply != NULL,
                                  "Error creating miss timeseries for query_id "
                                  "= %s action "
                                  "= %s: %s",
                                  query_id,
                                  action,
                                  c->errstr);
                        freeReplyObject(reply);

                        reply = redisCommand(c, incr_fmt, query_id, action);
                        mu_assert(reply != NULL,
                                  "Error creating miss timeseries for query_id "
                                  "= %s action "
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

void *consume_stream(void *vargp)
{
        redisContext *r;
        redisReply   *reply;
        redisReply   *reply2;

        int proc_id = getpid();
        /* pthread_t thread_id = pthread_self(); */

        const char *stream_name   = vargp;
        sds         last_id       = sdsnew("0");
        sds         redis_command = sdsempty();

        /* int block_time = 5000; */

        static const struct timeval timeout = {1, 500000}; // 1.5 seconds
        r = redisConnectWithTimeout("127.0.0.1", 6379, timeout);
        mu_assert(r != NULL, "Cannot connect to redis: %s", c->errstr);
        mu_assert(!r->err, "Error connecting to redis: %s", r->errstr);

        trace("consume thread (%d) stream name = %s", proc_id, stream_name);
        while (1) {
                sdsclear(redis_command);
                redis_command = sdscatprintf(
                    redis_command, "XRANGE %s %s +", stream_name, last_id);
                trace("Command: %s", redis_command);
                reply = redisCommand(r, redis_command);
                /* mu_assert(reply != NULL, */
                /*           "Error reading message from %s: %s", */
                /*           stream_name, */
                /*           r->errstr); */
                /**/
                /* mu_assert(reply->type == REDIS_REPLY_ARRAY, */
                /*           "should be type array -> %d", */
                /*           reply->type); */

                if (reply->type != REDIS_REPLY_ARRAY || reply->elements == 0) {
                        trace("End reading stream messages in %s", stream_name);
                        goto end_reading;
                }

                trace("Elements: %zu", reply->elements);

                for (size_t i = 0; i < reply->elements; i++) {
                        last_id =
                            sdscpy(last_id, reply->element[i]->element[0]->str);

                        trace("Reading Entry ID: %s", last_id);
                        for (size_t j = 1;
                             j < reply->element[i]->element[1]->elements;
                             j += 2) {
                                trace("\t%s: %s",
                                      reply->element[i]
                                          ->element[1]
                                          ->element[j - 1]
                                          ->str,
                                      reply->element[i]
                                          ->element[1]
                                          ->element[j]
                                          ->str);
                        }
                        trace("Deleting Entry ID: %s", last_id);

                        reply2 =
                            redisCommand(r, "XDEL %s %s", stream_name, last_id);
                        mu_assert(reply2 != NULL,
                                  "Error deletening message %s from %s: %s",
                                  last_id,
                                  stream_name,
                                  r->errstr);
                        freeReplyObject(reply2);
                }
                freeReplyObject(reply);
        }

end_reading:
        sdsfree(last_id);
        freeReplyObject(reply);
        redisFree(r);
        return 0;
}

void *generate_messages(void *vargp)
{
        redisContext *r;
        redisReply   *reply;

        int proc_id = getpid();
        /* pthread_t thread_id = pthread_self(); */

        const char *stream_name = vargp;

        trace("consume thread (%d) stream name = %s", proc_id, stream_name);

        static const struct timeval timeout = {1, 500000}; // 1.5 seconds
        r = redisConnectWithTimeout("127.0.0.1", 6379, timeout);
        mu_assert(r != NULL, "Cannot connect to redis: %s", c->errstr);
        mu_assert(!r->err, "Error connecting to redis: %s", r->errstr);

        /* Sending messages  */
        trace("sending messages to stream");
        for (int i = 0; i < 30; i++) {
                reply = redisCommand(r,
                                     "XADD %s * name %s id %d",
                                     stream_name,
                                     "messsage txt",
                                     i);
                mu_assert(reply != NULL,
                          "Error sending message to %s: %s",
                          stream_name,
                          r->errstr);
                freeReplyObject(reply);
        }

        redisFree(r);

        return 0;
}

char *test_streams(void)
{
        const char *stream_name = "cleancache";

        /* pthread_t consumer_thread_id, generator_thread_id; */
        /* pthread_create( */
        /*     &generator_thread_id, NULL, generate_messages, (void
         * *)stream_name);
         */
        /* pthread_create( */
        /*     &consumer_thread_id, NULL, consume_stream, (void *)stream_name);
         */
        /* pthread_join(generator_thread_id, NULL); */
        /* pthread_join(consumer_thread_id, NULL); */

        generate_messages((void *)stream_name);
        consume_stream((void *)stream_name);

        return 0;
}

char *test_exists(void)
{
        redisReply *r = 0;

        r = redisCommand(c, "HSET key val1 hola val2 mundo");
        mu_assert(r != NULL, "error on saving hash: %s", c->errstr);
        freeReplyObject(r);

        r = redisCommand(c, "EXISTS key");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking key exists: %s",
                  c->errstr);
        mu_assert(r->integer == 1, "key does not exist!!!!");
        debug("EXISTS key -> type: %d int: %lld str: %s",
              r->type,
              r->integer,
              r->str);
        freeReplyObject(r);

        r = redisCommand(c, "EXISTS non_existing_key");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking key exists: %s",
                  c->errstr);
        mu_assert(r->integer == 0, "non_existing_key exist!!!!");
        debug("EXISTS non_existing_key -> type: %d int: %lld str: %s",
              r->type,
              r->integer,
              r->str);
        freeReplyObject(r);

        r = redisCommand(c, "HGETALL key");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking key exists: %s",
                  c->errstr);
        debug("HGETALL key - elements: %zu type: %d -> reply_array: %d | "
              "reply_nil: %d",
              r->elements,
              r->type,
              REDIS_REPLY_ARRAY,
              REDIS_REPLY_NIL);
        freeReplyObject(r);

        r = redisCommand(c, "HGETALL non_existing_key");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking non_existing_key exists: %s",
                  c->errstr);
        debug("HGETALL non_existing_key - elements: %zu type: %d -> "
              "reply_array: %d | reply_nil: %d",
              r->elements,
              r->type,
              REDIS_REPLY_ARRAY,
              REDIS_REPLY_NIL);
        freeReplyObject(r);

        r = redisCommand(c, "HGET key val1");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking key exists: %s",
                  c->errstr);
        debug("HGET key val1 - elements: %zu type: %d -> reply_array: %d | "
              "reply_nil: %d",
              r->elements,
              r->type,
              REDIS_REPLY_ARRAY,
              REDIS_REPLY_NIL);
        freeReplyObject(r);

        r = redisCommand(c, "HGET non_existing_key val1");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking non_existing_key existsi: %s",
                  c->errstr);
        debug("HGET non_existing_key val1 - elements: %zu type: %d -> "
              "reply_array: %d | reply_nil: %d",
              r->elements,
              r->type,
              REDIS_REPLY_ARRAY,
              REDIS_REPLY_NIL);
        freeReplyObject(r);

        r = redisCommand(c, "HGET key non_existing_val");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking key existsi: %s",
                  c->errstr);
        debug("HGET key non_existing_val - elements: %zu type: %d -> "
              "reply_array: %d | reply_nil: %d",
              r->elements,
              r->type,
              REDIS_REPLY_ARRAY,
              REDIS_REPLY_NIL);
        freeReplyObject(r);

        return 0;
}

char *test_set(void)
{
        redisReply *r = 0;

        r = redisCommand(c, "SADD myset uno dos tres cuatro cinco seis siete");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error checking sadd myset: %s",
                  c->errstr);
        debug("HGET key non_existing_val - type: %d", r->type);
        freeReplyObject(r);

        r = redisCommand(c, "SMEMBERS myset");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "error semembers myset: %s",
                  c->errstr);
        debug("HGET key non_existing_val - elements: %zu type: %d -> "
              "reply_array: %d | reply_nil: %d",
              r->elements,
              r->type,
              REDIS_REPLY_ARRAY,
              REDIS_REPLY_NIL);

        for (size_t i = 0; i < r->elements; i++) {
                debug("%zu -> %s", i, r->element[i]->str);
        }
        freeReplyObject(r);

        return 0;
}

char *test_double(void)
{
        redisReply *r;

        r = redisCommand(c,
                         "HSET doublekey valor %f otro %f entero %d",
                         8.541424565,
                         123.45657,
                         67);
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "HSET doublekey: %s",
                  c->errstr);
        freeReplyObject(r);

        r = redisCommand(c, "HGETALL doublekey");
        mu_assert(r != NULL && r->type != REDIS_REPLY_ERROR,
                  "HSET doublekey: %s",
                  c->errstr);

        for (size_t i = 0; i < r->elements; i += 2) {
                debug("element [%zu, %zu] types [%d, %d]: %s (%8.2f)",
                      i,
                      i + 1,
                      r->element[i]->type,
                      r->element[i + 1]->type,
                      r->element[i]->str,
                      atof(r->element[i + 1]->str));
                switch (r->element[i + 1]->type) {
                case REDIS_REPLY_BIGNUM:
                        debug("BIGNUM (%d) %s %lld (%s)",
                              r->element[i + 1]->type,
                              r->element[i]->str,
                              r->element[i + 1]->integer,
                              r->element[i + 1]->str);
                        break;
                case REDIS_REPLY_BOOL:
                        debug("BOOL (%d) %s %lld (%s)",
                              r->element[i + 1]->type,
                              r->element[i]->str,
                              r->element[i + 1]->integer,
                              r->element[i + 1]->str);
                        break;
                case REDIS_REPLY_DOUBLE:
                        debug("DOUBLE (%d) %s %8.2f %f (%s)",
                              r->element[i + 1]->type,
                              r->element[i]->str,
                              r->element[i + 1]->dval,
                              r->element[i + 1]->dval,
                              r->element[i + 1]->str);
                        break;
                case REDIS_REPLY_INTEGER:
                        debug("INTEGER (%d) %s %lld (%s)",
                              r->element[i + 1]->type,
                              r->element[i]->str,
                              r->element[i + 1]->integer,
                              r->element[i + 1]->str);
                        break;
                case REDIS_REPLY_STRING:
                        debug("STRING (%d) %s %s",
                              r->element[i + 1]->type,
                              r->element[i]->str,
                              r->element[i + 1]->str);
                        break;
                case REDIS_REPLY_NIL:
                        debug("NIL (%d) %s %s",
                              r->element[i + 1]->type,
                              r->element[i]->str,
                              r->element[i + 1]->str);
                        break;
                default:
                        debug("DEFAULT (%d) %s %s",
                              r->element[i + 1]->type,
                              r->element[i]->str,
                              r->element[i + 1]->str);
                        break;
                }
        }
        freeReplyObject(r);

        return 0;
}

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
        mu_run_test(test_exists);
        mu_run_test(test_set);
        mu_run_test(test_double);
        mu_run_test(test_closeconnection);

        return NULL;
}

RUN_TESTS(all_tests)
