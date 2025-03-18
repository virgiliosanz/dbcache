#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include <hiredis.h>

#include <core/dbg.h>
#include <core/macros.h>

#include <dbcache/redis.h>

typedef struct redis_socket {
        int                  id;
        pthread_mutex_t      mutex;
        int                  inuse;
        struct redis_socket *next;
        enum { sockunconnected, sockconnected } state;
        void *conn;
} redis_socket_s;

typedef struct redis_instance {
        time_t              connect_after;
        redis_socket_s     *redis_pool;
        redis_socket_s     *last_used;
        const conf_redis_s *config;
} redis_instance_s;

#define MAX_REDIS_SOCKS (1024)

static int  init_socketpool(redis_instance_s *inst);
static void free_pool(redis_instance_s *inst);

static int  connect_single_socket(redis_socket_s   *redisocket,
                                  redis_instance_s *inst);
static int  close_socket(redis_instance_s *inst, redis_socket_s *redisocket);
static void authenticate(redisContext *c, const sds usr, const sds pwd);

static void *vcommand(redis_socket_s   *redisocket,
                      redis_instance_s *instance,
                      const char       *format,
                      va_list           ap);

redis_instance_s *redis_pool_create(const conf_redis_s *config)
{
        redis_instance_s *inst;

        inst = malloc(sizeof(redis_instance_s));
        memset(inst, 0, sizeof(redis_instance_s));

        /* Assign config */
        inst->config = config;

        /* Check config */
        error_if(inst->config->num_redis_socks > MAX_REDIS_SOCKS,
                 error,
                 "redis sockets number (%d) cannot exceed MAX_REDIS_SOCKS (%d)",
                 inst->config->num_redis_socks,
                 MAX_REDIS_SOCKS);
        error_if(inst->config->connect_timeout < 0,
                 error,
                 "redis connect timeout cannot be a negative number: %d",
                 inst->config->connect_timeout);
        error_if(inst->config->net_readwrite_timeout < 0,
                 error,
                 "redis net readwrite timeout cannot be a negative number: %d",
                 inst->config->net_readwrite_timeout);
        error_if(
            inst->config->connect_failure_retry_delay < 0,
            error,
            "redis connect failure retry delay cannot be a negative number: %d",
            inst->config->connect_failure_retry_delay);

        debug("attempting to connect to the endpoint "
              "with connect_timeout %d net_readwrite_timeout %d",
              inst->config->connect_timeout,
              inst->config->net_readwrite_timeout);

        info("creating redis socket pool...");
        error_if(
            init_socketpool(inst) < 0, error, "error connecting to endpoint");

        info("redis connection: OK");

        return inst;

        return 0;

error:

        error("cannot connect to redis.... :-(");
        redis_pool_destroy(inst);
        return NULL;
}

int redis_pool_destroy(redis_instance_s *inst)
{
        if (inst == NULL) return -1;

        if (inst->redis_pool) {
                free_pool(inst);
        }

        free(inst);

        return 0;
}

redis_socket_s *redis_get_socket(redis_instance_s *inst)
{
        redis_socket_s *cur, *start;
        int             tried_to_connect = 0;
        int             unconnected      = 0;
        int             rcode, locked;

        /*
         *  Start at the last place we left off.
         */
        start = inst->last_used;
        if (!start) start = inst->redis_pool;

        cur = start;

        locked = 0;
        while (cur) {
                /*
                 *  If this socket is in use by another thread,
                 *  skip it, and try another socket.
                 *
                 *  If it isn't used, then grab it ourselves.
                 */
                if ((rcode = pthread_mutex_trylock(&cur->mutex)) != 0) {
                        goto next;
                } /* else we now have the lock */
                else {
                        locked = 1;
                        debug("obtained lock with handle %d", cur->id);
                }

                if (cur->inuse == 1) {
                        if (locked) {
                                if ((rcode = pthread_mutex_unlock(
                                         &cur->mutex)) != 0) {
                                        warn("Can not release lock with handle "
                                             "%d: returns (%d)",
                                             cur->id,
                                             rcode);
                                } else {
                                        warn("released lock with handle %d",
                                             cur->id);
                                }
                        }
                        goto next;
                } else {
                        cur->inuse = 1;
                }

                /*
                 *  If we happen upon an unconnected socket, and
                 *  this instance's grace period on
                 *  (re)connecting has expired, then try to
                 *  connect it.  This should be really rare.
                 */
                if ((cur->state == sockunconnected) &&
                    (time(NULL) > inst->connect_after)) {
                        info("trying to (re)connect unconnected handle %d ...",
                             cur->id);
                        tried_to_connect++;
                        connect_single_socket(cur, inst);
                }

                /* if we still aren't connected, ignore this handle */
                if (cur->state == sockunconnected) {
                        debug("Ignoring unconnected handle %d ...", cur->id);
                        unconnected++;

                        cur->inuse = 0;

                        if ((rcode = pthread_mutex_unlock(&cur->mutex)) != 0) {
                                error("Can not release lock with handle %d: "
                                      "returns (%d)",
                                      cur->id,
                                      rcode);
                        } else {
                                debug("released lock with handle %d", cur->id);
                        }

                        goto next;
                }

                /* should be connected, grab it */
                debug("obtained redis socket id: %d", cur->id);

                if (unconnected != 0 || tried_to_connect != 0) {
                        warn("got socket %d after skipping %d unconnected "
                             "handles, "
                             "tried to reconnect %d though",
                             cur->id,
                             unconnected,
                             tried_to_connect);
                }

                /*
                 *  The socket is returned in the locked
                 *  state.
                 *
                 *  We also remember where we left off,
                 *  so that the next search can start from
                 *  here.
                 *
                 *  Note that multiple threads MAY over-write
                 *  the 'inst->last_used' variable.  This is OK,
                 *  as it's a pointer only used for reading.
                 */
                inst->last_used = cur->next;
                return cur;

                /* move along the list */
        next:
                cur = cur->next;

                /*
                 *  Because we didnt start at the start, once we
                 *  hit the end of the linklist, we should go
                 *  back to the beginning and work toward the
                 *  middle!
                 */
                if (!cur) {
                        cur = inst->redis_pool;
                }

                /*
                 *  If we're at the socket we started
                 */
                if (cur == start) {
                        break;
                }
        }

        /* We get here if every redis handle is unconnected and
         * unconnectABLE, or in use */
        warn("there are no redis handles to use! skipped %d, tried to connect "
             "%d",
             unconnected,
             tried_to_connect);

        return NULL;
}

int redis_release_socket(redis_instance_s *inst, redis_socket_s *redisocket)
{
        int rcode;

        (void)inst;
        if (redisocket == NULL) {
                warn("release socket NULL");
                return 0;
        }

        if (redisocket->inuse != 1) {
                error("I'm NOT in use (%d). Bug?", redisocket->id);
        }

        redisocket->inuse = 0;

        // flush
        redisReply *r = redisCommand(redisocket->conn, "PING");
        freeReplyObject(r);

        // flushes the content in redis buffer

        if ((rcode = pthread_mutex_unlock(&redisocket->mutex)) != 0) {
                error("can not release lock with handle %d: returns (%d)",
                      redisocket->id,
                      rcode);
        } else {
                debug("released lock with handle %d", redisocket->id);
        }

        return 0;
}

void *redis_command(redis_socket_s   *redisocket,
                    redis_instance_s *inst,
                    const char       *format,
                    ...)
{
        va_list ap;
        void   *reply;
        va_start(ap, format);
        reply = vcommand(redisocket, inst, format, ap);
        va_end(ap);
        return reply;
}

int redis_append_command(redis_socket_s   *redisocket,
                         redis_instance_s *inst,
                         const char       *format,
                         ...)
{
        UNUSED(inst);
        va_list ap;
        int     ret;
        va_start(ap, format);
        ret = redisvAppendCommand(redisocket->conn, format, ap);
        /* ret = append_vcommand(redisocket, inst, format, ap); */
        va_end(ap);
        return ret;
}

const char *redis_errstr(const redis_socket_s *redisocket)
{
        redisContext *c = (redisContext *)redisocket->conn;
        return c->errstr;
}

/***********************************************************
 * Helper functions
 ***********************************************************/
static int init_socketpool(redis_instance_s *inst)
{
        int             i, rcode;
        int             success = 0;
        redis_socket_s *redisocket;

        inst->connect_after = 0;
        inst->redis_pool    = NULL;

        for (i = 0; i < inst->config->num_redis_socks; i++) {
                redisocket        = malloc(sizeof(redis_socket_s));
                redisocket->conn  = NULL;
                redisocket->id    = i;
                redisocket->state = sockunconnected;
                redisocket->inuse = 0;

                rcode = pthread_mutex_init(&redisocket->mutex, NULL);
                error_if(rcode != 0,
                         error,
                         "failed to init lock: returns (%d)",
                         rcode);

                if (time(NULL) > inst->connect_after) {
                        /*
                         *  This sets the redisocket->state, and
                         *  possibly also inst->connect_after
                         */
                        if (connect_single_socket(redisocket, inst) == 0) {
                                success = 1;
                        }
                }

                /* Add this socket to the list of sockets */
                redisocket->next = inst->redis_pool;
                inst->redis_pool = redisocket;
        }

        inst->last_used = NULL;

        warn_if(!success, "failed to connect to any redis server.");

        return 0;

error:
        free(redisocket);
        return -1;
}

static void free_pool(redis_instance_s *inst)
{
        redis_socket_s *cur;
        redis_socket_s *next;

        for (cur = inst->redis_pool; cur; cur = next) {
                next = cur->next;
                close_socket(inst, cur);
        }

        inst->redis_pool = NULL;
        inst->last_used  = NULL;
}

/*
 * Connect to a server.  If error, set this socket's state to be
 * "sockunconnected" and set a grace period, during which we won't try
 * connecting again (to prevent unduly lagging the server and being
 * impolite to a server that may be having other issues).  If
 * successful in connecting, set state to sockconnected.
 * - hh
 */
static int connect_single_socket(redis_socket_s   *redisocket,
                                 redis_instance_s *inst)
{
        redisContext  *c;
        struct timeval timeout[2];

        // debug("connecting to socket id #%d", redisocket->id);

        /* convert timeout (ms) to timeval */
        timeout[0].tv_sec  = inst->config->connect_timeout / 1000;
        timeout[0].tv_usec = 1000 * (inst->config->connect_timeout % 1000);
        timeout[1].tv_sec  = inst->config->net_readwrite_timeout / 1000;
        timeout[1].tv_usec =
            1000 * (inst->config->net_readwrite_timeout % 1000);

        /*
         * Get the target host and port from the backup index
         */
        c = redisConnectWithTimeout(
            inst->config->host, inst->config->port, timeout[0]);
        if (c && c->err == 0) {
                // debug("connected new redis handle #%d", redisocket->id);
                redisocket->conn  = c;
                redisocket->state = sockconnected;

                if (redisSetTimeout(c, timeout[1]) != REDIS_OK) {
                        warn("failed to set timeout: blocking-mode: %d, %s",
                             (c->flags & REDIS_BLOCK),
                             c->errstr);
                }

                if (redisEnableKeepAlive(c) != REDIS_OK) {
                        warn("failed to enable keepalive: %s", c->errstr);
                }

                authenticate(c, inst->config->username, inst->config->password);

                return 0;
        }

        redisocket->conn  = NULL;
        redisocket->state = sockunconnected;

        inst->connect_after =
            time(NULL) + inst->config->connect_failure_retry_delay;

        return -1;
}

static int close_socket(redis_instance_s *inst, redis_socket_s *redisocket)
{
        int rcode;

        (void)inst;

        //        debug("closing socket =%d #%d", redisocket->state,
        //        redisocket->id);

        if (redisocket->state == sockconnected) {
                redisFree(redisocket->conn);
        }

        if (redisocket->inuse) {
                error("I'm still in use. Bug?");
        }

        rcode = pthread_mutex_destroy(&redisocket->mutex);
        if (rcode != 0) {
                warn("failed to destroy lock: returns (%d)", rcode);
        }

        free(redisocket);
        return 0;
}

static void authenticate(redisContext *c, const sds usr, const sds pwd)
{
        if (pwd && sdslen(pwd) > 0) {
                redisReply *reply = 0;
                if (usr && sdslen(usr) > 0) {
                        reply = redisCommand(c, "auth %s %s", usr, pwd);
                } else {
                        reply = redisCommand(c, "auth %s", pwd);
                }
                warn_if((reply != REDIS_OK) ||
                            (strncmp("OK", reply->str, 2) != 0),
                        "authentication failed for %s/%s: %s",
                        usr,
                        pwd,
                        c->errstr);

                freeReplyObject(reply);
        }
}

static void *vcommand(redis_socket_s   *redisocket,
                      redis_instance_s *inst,
                      const char       *format,
                      va_list           ap)
{
        va_list       ap2;
        void         *reply;
        redisContext *c;

        va_copy(ap2, ap);

        /* forward to hiredis API */
        c     = redisocket->conn;
        reply = redisvCommand(c, format, ap);

        if (reply == NULL) {
                /* Once an error is returned the context cannot be reused and
                   you shoud set up a new connection.
                 */

                /* close the socket that failed */
                redisFree(c);

                /* reconnect the socket */
                error_if(connect_single_socket(redisocket, inst) < 0,
                         error,
                         "reconnect failed, server down?");

                /* retry on the newly connected socket */
                c     = redisocket->conn;
                reply = redisvCommand(c, format, ap2);
                error_if(reply == NULL,
                         error,
                         "failed after reconnect: %s (%d)",
                         c->errstr,
                         c->err);
        }

error:
        va_end(ap2);
        return reply;
}

void redis_flush(redis_socket_s *sock) { redisGetReply(sock->conn, NULL); }
