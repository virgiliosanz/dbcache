// #define DEBUG_HERE

#include <string.h>
#include <sys/time.h>

#include <async.h>
#include <hiredis.h>

#include <adapters/libevent.h>

#include <core/dbg.h>
#include <core/macros.h>

#include <common/redis.h>

// --------------------------------------------------------------------
// Helper functions
// --------------------------------------------------------------------
static void connect_cb(const redisAsyncContext *c, int status);
static void disconnect_cb(const redisAsyncContext *c, int status);
static void check_auth_cb(redisAsyncContext *c, void *r, void *privdata);

// --------------------------------------------------------------------
// Implementation functions
// --------------------------------------------------------------------
redisContext *redis_alloc(const conf_redis_s *cfg)
{
        redisContext *c   = 0;
        int           ret = 0;
        error_if(cfg == NULL, error, DBC_ERR_NOMEM);

        struct timeval timeout = { cfg->connect_timeout, 0 };
        c = redisConnectWithTimeout(cfg->host, cfg->port, timeout);
        error_if(c == NULL, error, "Error connecting to redis");

        ret = redisSetTcpUserTimeout(c, cfg->net_readwrite_timeout);
        warn_if(ret == REDIS_ERR, "Cannot set readwrite timeout %s", c->errstr);

        ret = redisEnableKeepAlive(c);
        warn_if(ret == REDIS_ERR, "Cannot set redis socket keetAlive: %s",
                c->errstr);

        if (cfg->password != NULL && strlen(cfg->password) > 0) {
                char       *username = cfg->username == NULL ? "default" :
                                                               cfg->username;
                redisReply *r =
                        redisCommand(c, "auth %s %s", username, cfg->password);
                if (r == NULL && r->type == REDIS_REPLY_ERROR) {
                        error("Error connecting to redis: %s", r->str);
                        redisFree(c);
                        c = 0;
                }
                freeReplyObject(r);
        }

error:
        return c;
}

redisAsyncContext *redis_async_alloc(const conf_redis_s *cfg,
                                     struct event_base  *base)
{
        redisAsyncContext *c = 0;
        error_if(cfg == NULL, error, DBC_ERR_NOMEM);
        error_if(base == NULL, error, DBC_ERR_NOMEM);

        redisOptions options = { 0 };
        REDIS_OPTIONS_SET_TCP(&options, cfg->host, cfg->port);

        struct timeval timeout  = { cfg->connect_timeout, 0 };
        options.connect_timeout = &timeout;

        c = redisAsyncConnectWithOptions(&options);
        if (c->err) {
                /* Let *c leak for now... */
                error("Error: %s\n", c->errstr);
                return NULL;
        }

        redisLibeventAttach(c, base);
        redisAsyncSetConnectCallback(c, connect_cb);
        redisAsyncSetDisconnectCallback(c, disconnect_cb);

        if (cfg->password != NULL && strlen(cfg->password) > 0) {
                char *username = cfg->username == NULL ? "default" :
                                                         cfg->username;
                redisAsyncCommand(c, check_auth_cb, (void *)cfg, "auth %s %s",
                                  username, cfg->password);
        }

        return c;

error:
        return 0;
}

void redis_default_cb(redisAsyncContext *c, void *reply, void *data)
{
        redisReply *r   = reply;
        char       *msg = data;

        if (r == NULL) {
                warn("reply == NULL -> '%s' for: '%s' ",
                     c->errstr ? c->errstr : "Unknown error", msg);
        } else if (r->type == REDIS_REPLY_ERROR) {
                warn("r->type error -> '%s' for '%s'", r->str, msg);
        }

        return;
}

// --------------------------------------------------------------------
// Helper functions
// --------------------------------------------------------------------
static void connect_cb(const redisAsyncContext *c, int status)
{
        if (status != REDIS_OK) {
                error("Cannot connect...: %s", c->errstr);
                return;
        }
        debug("Connected to redis...");
}

static void disconnect_cb(const redisAsyncContext *c, int status)
{
        if (status != REDIS_OK) {
                error("disconnectng from redis...: %s", c->errstr);
                return;
        }
        debug("Disconnected fron redis...");
}

static void check_auth_cb(redisAsyncContext *c, void *r, void *privdata)
{
        UNUSED(privdata);

        redisReply *reply = r;
        error_if(!reply, error, "error doing redis auth: %s", c->errstr);
        error_if(reply->type == REDIS_REPLY_ERROR, error,
                 "error conecting with user pass...");

        debug("redis authentication Ok!");

error:
        return;
}
