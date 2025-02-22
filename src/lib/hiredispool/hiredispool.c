#include <core/dbg.h>
#include <hiredis.h>
#include <hiredispool/hiredispool.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#define MAX_REDIS_SOCKS 1000

static int  redis_init_socketpool(redis_instance_t *inst);
static void redis_poolfree(redis_instance_t *inst);
static int  connect_single_socket(redis_socket_t   *redisocket,
                                  redis_instance_t *inst);
static int  redis_close_socket(redis_instance_t *inst,
                               redis_socket_t   *redisocket);

int redis_pool_create(const redis_config_t *config, redis_instance_t **instance)
{
    int               i;
    char             *host;
    int               port;
    redis_instance_t *inst;

    inst = malloc(sizeof(redis_instance_t));
    memset(inst, 0, sizeof(redis_instance_t));

    inst->config = malloc(sizeof(redis_config_t));
    memset(inst->config, 0, sizeof(redis_config_t));

    check(config->endpoints != NULL || config->num_endpoints > 0,
          "must provide at least 1 redis endpoint");

    /* Assign config */
    inst->config->endpoints =
        malloc(sizeof(redis_endpoint_t) * config->num_endpoints);
    memcpy(inst->config->endpoints,
           config->endpoints,
           sizeof(redis_endpoint_t) * config->num_endpoints);
    inst->config->num_endpoints         = config->num_endpoints;
    inst->config->connect_timeout       = config->connect_timeout;
    inst->config->net_readwrite_timeout = config->net_readwrite_timeout;
    inst->config->num_redis_socks       = config->num_redis_socks;
    inst->config->connect_failure_retry_delay =
        config->connect_failure_retry_delay;

    /* Check config */
    check(inst->config->num_redis_socks < MAX_REDIS_SOCKS,
          "number of redis sockets (%d) cannot exceed MAX_REDIS_SOCKS (%d)",
          inst->config->num_redis_socks,
          MAX_REDIS_SOCKS);

    if (inst->config->connect_timeout <= 0) inst->config->connect_timeout = 0;
    if (inst->config->net_readwrite_timeout <= 0)
        inst->config->net_readwrite_timeout = 0;
    if (inst->config->connect_failure_retry_delay <= 0)
        inst->config->connect_failure_retry_delay = -1;

    for (i = 0; i < inst->config->num_endpoints; i++) {
        host = inst->config->endpoints[i].host;
        port = inst->config->endpoints[i].port;
        check(host != NULL || strlen(host) > 0 || port > 0 || port < 65535,
              "invalid redis endpoint @%d: %s:%d",
              i,
              host,
              port);
        log_info("got redis endpoint @%d: %s:%d", i, host, port);
    }

    log_info("attempting to connect to above endpoints "
             "with connect_timeout %d net_readwrite_timeout %d",
             inst->config->connect_timeout,
             inst->config->net_readwrite_timeout);

    check(redis_init_socketpool(inst) >= 0, "error connecting to endpoints");

    *instance = inst;

    return 0;

error:

    redis_pool_destroy(inst);
    return -1;
}

int redis_pool_destroy(redis_instance_t *instance)
{
    redis_instance_t *inst = instance;

    if (inst == NULL) return -1;

    if (inst->redis_pool) {
        redis_poolfree(inst);
    }

    if (inst->config) {
        /*
         *  Free up dynamically allocated pointers.
         */
        free(inst->config->endpoints);

        free(inst->config);
        inst->config = NULL;
    }

    free(inst);

    return 0;
}

static int redis_init_socketpool(redis_instance_t *inst)
{
    int             i, rcode;
    int             success = 0;
    redis_socket_t *redisocket;

    inst->connect_after = 0;
    inst->redis_pool    = NULL;

    for (i = 0; i < inst->config->num_redis_socks; i++) {
        debug("starting %d", i);

        redisocket         = malloc(sizeof(redis_socket_t));
        redisocket->conn   = NULL;
        redisocket->id     = i;
        redisocket->backup = i % inst->config->num_endpoints;
        redisocket->state  = sockunconnected;
        redisocket->inuse  = 0;

        rcode = pthread_mutex_init(&redisocket->mutex, NULL);
        check(rcode == 0, "failed to init lock: returns (%d)", rcode);
    }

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

    inst->last_used = NULL;

    if (!success) {
        log_warn("failed to connect to any redis server.");
    }

    return 0;

error:
    free(redisocket);
    return -1;
}

static void redis_poolfree(redis_instance_t *inst)
{
    redis_socket_t *cur;
    redis_socket_t *next;

    for (cur = inst->redis_pool; cur; cur = next) {
        next = cur->next;
        redis_close_socket(inst, cur);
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
static int connect_single_socket(redis_socket_t   *redisocket,
                                 redis_instance_t *inst)
{
    int            i;
    redisContext  *c;
    struct timeval timeout[2];
    char          *host;
    int            port;

    debug("attempting to connect #%d @%d", redisocket->id, redisocket->backup);

    /* convert timeout (ms) to timeval */
    timeout[0].tv_sec  = inst->config->connect_timeout / 1000;
    timeout[0].tv_usec = 1000 * (inst->config->connect_timeout % 1000);
    timeout[1].tv_sec  = inst->config->net_readwrite_timeout / 1000;
    timeout[1].tv_usec = 1000 * (inst->config->net_readwrite_timeout % 1000);

    for (i = 0; i < inst->config->num_endpoints; i++) {
        /*
         * Get the target host and port from the backup index
         */
        host = inst->config->endpoints[redisocket->backup].host;
        port = inst->config->endpoints[redisocket->backup].port;

        c = redisConnectWithTimeout(host, port, timeout[0]);
        if (c && c->err == 0) {
            debug("connected new redis handle #%d @%d",
                  redisocket->id,
                  redisocket->backup);
            redisocket->conn  = c;
            redisocket->state = sockconnected;
            if (inst->config->num_endpoints > 1) {
                /* Select the next _random_ endpoint as the new backup */
                redisocket->backup =
                    (redisocket->backup +
                     (1 + rand() % (inst->config->num_endpoints - 1))) %
                    inst->config->num_endpoints;
            }

            if (redisSetTimeout(c, timeout[1]) != REDIS_OK) {
                log_warn("failed to set timeout: blocking-mode: %d, %s",
                         (c->flags & REDIS_BLOCK),
                         c->errstr);
            }

            if (redisEnableKeepAlive(c) != REDIS_OK) {
                log_warn("failed to enable keepalive: %s", c->errstr);
            }

            return 0;
        }

        /* We have tried the last one but still fail */
        if (i == inst->config->num_endpoints - 1) break;

        /* We have more backups to try */
        if (c) {
            log_warn(
                "failed to connect redis handle #%d @%d: %s, trying backup",
                redisocket->id,
                redisocket->backup,
                c->errstr);
            redisFree(c);
        } else {
            log_warn("can't allocate redis handle #%d @%d, trying backup",
                     redisocket->id,
                     redisocket->backup);
        }
        redisocket->backup =
            (redisocket->backup + 1) % inst->config->num_endpoints;
    }

    /*
     *  Error, or SERVER_DOWN.
     */
    if (c) {
        log_warn("failed to connect redis handle #%d @%d: %s",
                 redisocket->id,
                 redisocket->backup,
                 c->errstr);
        redisFree(c);
    } else {
        log_warn("can't allocate redis handle #%d @%d",
                 redisocket->id,
                 redisocket->backup);
    }
    redisocket->conn   = NULL;
    redisocket->state  = sockunconnected;
    redisocket->backup = (redisocket->backup + 1) % inst->config->num_endpoints;

    inst->connect_after =
        time(NULL) + inst->config->connect_failure_retry_delay;

    return -1;
}

static int redis_close_socket(redis_instance_t *inst,
                              redis_socket_t   *redisocket)
{
    int rcode;

    (void)inst;

    debug("Closing redis socket =%d #%d @%d",
          redisocket->state,
          redisocket->id,
          redisocket->backup);

    if (redisocket->state == sockconnected) {
        redisFree(redisocket->conn);
    }

    if (redisocket->inuse) {
        log_err("I'm still in use. Bug?");
    }

    rcode = pthread_mutex_destroy(&redisocket->mutex);
    if (rcode != 0) {
        log_warn("failed to destroy lock: returns (%d)", rcode);
    }

    free(redisocket);
    return 0;
}

redis_socket_t *redis_get_socket(redis_instance_t *inst)
{
    redis_socket_t *cur, *start;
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
                if ((rcode = pthread_mutex_unlock(&cur->mutex)) != 0) {
                    log_warn(
                        "Can not release lock with handle %d: returns (%d)",
                        cur->id,
                        rcode);
                } else {
                    log_warn("released lock with handle %d", cur->id);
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
            log_info("trying to (re)connect unconnected handle %d ...",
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
                log_err("Can not release lock with handle %d: returns (%d)",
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
            log_info("got socket %d after skipping %d unconnected handles, "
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
    log_warn(
        "there are no redis handles to use! skipped %d, tried to connect %d",
        unconnected,
        tried_to_connect);

    return NULL;
}

int redis_release_socket(redis_instance_t *inst, redis_socket_t *redisocket)
{
    int rcode;

    (void)inst;
    if (redisocket == NULL) {
        return 0;
    }

    if (redisocket->inuse != 1) {
        log_err("I'm NOT in use. Bug?");
    }
    redisocket->inuse = 0;

    if ((rcode = pthread_mutex_unlock(&redisocket->mutex)) != 0) {
        log_err("can not release lock with handle %d: returns (%d)",
                redisocket->id,
                rcode);
    } else {
        debug("released lock with handle %d", redisocket->id);
    }

    debug("released redis socket id: %d", redisocket->id);

    return 0;
}

void *redis_command(redis_socket_t   *redisocket,
                    redis_instance_t *inst,
                    const char       *format,
                    ...)
{
    va_list ap;
    void   *reply;
    va_start(ap, format);
    reply = redis_vcommand(redisocket, inst, format, ap);
    va_end(ap);
    return reply;
}

void *redis_vcommand(redis_socket_t   *redisocket,
                     redis_instance_t *inst,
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
        /* Once an error is returned the context cannot be reused and you shoud
           set up a new connection.
         */

        /* close the socket that failed */
        redisFree(c);

        /* reconnect the socket */
        check(connect_single_socket(redisocket, inst) >= 0,
              "reconnect failed, server down?");

        /* retry on the newly connected socket */
        c     = redisocket->conn;
        reply = redisvCommand(c, format, ap2);
        check(reply != NULL,
              "failed after reconnect: %s (%d)",
              c->errstr,
              c->err);
    }

error:
    va_end(ap2);
    return reply;
}
