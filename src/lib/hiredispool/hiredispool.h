/* Author:   Huanghao
 * Date:     2017-2
 * Revision: 0.1
 * Url: https://github.com/aclisp/hiredispool.git
 * Function: Simple lightweight connection pool for hiredis
 *     + Connection pooling
 *     + Auto-reconnect and retry
 *     + Multiple server endpoints
 * Usage:
 */
#pragma once

#include <pthread.h>
#include <stdarg.h>

/* Constants */
#define HIREDISPOOL_MAJOR 0
#define HIREDISPOOL_MINOR 1
#define HIREDISPOOL_PATCH 1
#define HIREDISPOOL_SONAME 0.1

/* Types */
typedef struct redis_endpoint {
    char host[256];
    int  port;
} redis_endpoint_t;

typedef struct redis_config {
    redis_endpoint_t *endpoints;
    int               num_endpoints;
    int               connect_timeout;
    int               net_readwrite_timeout;
    int               num_redis_socks;
    int               connect_failure_retry_delay;
} redis_config_t;

typedef struct redis_socket {
    int                  id;
    int                  backup;
    pthread_mutex_t      mutex;
    int                  inuse;
    struct redis_socket *next;
    enum { sockunconnected, sockconnected } state;
    void *conn;
} redis_socket_t;

typedef struct redis_instance {
    time_t          connect_after;
    redis_socket_t *redis_pool;
    redis_socket_t *last_used;
    redis_config_t *config;
} redis_instance_t;

/* Functions */
int redis_pool_create(const redis_config_t *config,
                      redis_instance_t    **instance);
int redis_pool_destroy(redis_instance_t *instance);

redis_socket_t *redis_get_socket(redis_instance_t *instance);
int             redis_release_socket(redis_instance_t *instance,
                                     redis_socket_t   *redisocket);

void *redis_command(redis_socket_t   *redisocket,
                    redis_instance_t *instance,
                    const char       *format,
                    ...);
void *redis_vcommand(redis_socket_t   *redisocket,
                     redis_instance_t *instance,
                     const char       *format,
                     va_list           ap);
