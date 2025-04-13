#undef NDEBUG
#define DEBUG_HERE

#include <signal.h>
#include <stdio.h>

#include <adapters/libevent.h>
#include <async.h>
#include <hiredis.h>

#include <core/macros.h>
#include <core/minunit.h>

redisAsyncContext *c = 0;

static void getCallback(redisAsyncContext *c, void *r, void *privdata)
{
        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s\n", c->errstr);
                return;
        }
        trace("argv[%s]: %s\n", (char *)privdata, reply->str);
}

static void closeConnectionCallback(redisAsyncContext *c, void *r,
                                    void *privdata)
{
        UNUSED(privdata);

        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s\n", c->errstr);
                return;
        }
        trace("reply: %s\n", reply->str);

        redisAsyncDisconnect(c);
}

static void connectCallback(const redisAsyncContext *c, int status)
{
        if (status != REDIS_OK) {
                printf("Error: %s\n", c->errstr);
                return;
        }
        trace("Connected...\n");
}

static void disconnectCallback(const redisAsyncContext *c, int status)
{
        if (status != REDIS_OK) {
                printf("Error: %s\n", c->errstr);
                return;
        }
        trace("Disconnected...\n");
}
static void checkLocalVars(redisAsyncContext *c, void *r, void *privdata)
{
        redisReply *reply = r;
        if (!reply) {
                error("errstr: %s\n", c->errstr);
                return;
        }
        trace("get key: %s local var: %s", reply->str, (char *)privdata);
}

char *test_newconnection(void)
{
        signal(SIGPIPE, SIG_IGN);

        struct event_base *base    = event_base_new();
        redisOptions       options = { 0 };
        REDIS_OPTIONS_SET_TCP(&options, "127.0.0.1", 6379);
        struct timeval tv       = { 0 };
        tv.tv_sec               = 1;
        options.connect_timeout = &tv;

        c = redisAsyncConnectWithOptions(&options);
        mu_assert(!c->err, "Error: %s\n", c->errstr);

        redisLibeventAttach(c, base);
        redisAsyncSetConnectCallback(c, connectCallback);
        redisAsyncSetDisconnectCallback(c, disconnectCallback);

        redisAsyncCommand(c, NULL, NULL, "SET key %s", "hola");
        redisAsyncCommand(c, getCallback, (char *)"end-1", "GET key");

        char prueba[50] = { 0 };
        for (int i = 0; i < 1000; i++) {
                sprintf(prueba, "Hola Amigo %d!", i);
                redisAsyncCommand(c, checkLocalVars, prueba, "GET key");
        }

        redisAsyncCommand(c, closeConnectionCallback, 0, "ping");
        event_base_dispatch(base);
        event_base_free(base);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_newconnection);

        return NULL;
}

RUN_TESTS(all_tests)
