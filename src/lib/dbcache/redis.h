/* Author:   Huanghao
 * Date:     2017-2
 * Revision: 0.1
 * Url: https://github.com/aclisp/hiredispool.git
 * Function: Simple lightweight connection pool for hiredis
 *     + Connection pooling
 *     + Auto-reconnect and retry
 *     + Multiple server endpoints
 * Usage:
 * Notes (vsanz):
 *  - Remove multinode connection and backup.
 *  - Use dbcache general configuration
 */
#pragma once

#include <dbcache/config.h>
#include <hiredis.h>

typedef struct redis_socket   redis_socket_s;
typedef struct redis_instance redis_instance_s;

/* Functions */
redis_instance_s *redis_pool_create(const conf_redis_s *config);
int               redis_pool_destroy(redis_instance_s *instance);

redis_socket_s *redis_get_socket(redis_instance_s *instance);
int             redis_release_socket(redis_instance_s *instance,
                                     redis_socket_s   *redisocket);

void *redis_command(redis_socket_s   *redisocket,
                    redis_instance_s *instance,
                    const char       *format,
                    ...);
int   redis_append_command(redis_socket_s   *redisocket,
                           redis_instance_s *instance,
                           const char       *format,
                           ...);

const char *redis_errstr(const redis_socket_s *redisocket);
void        redis_flush(redis_socket_s *sock);
