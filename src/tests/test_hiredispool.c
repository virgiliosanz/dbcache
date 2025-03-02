#undef NDEBUG

#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include <hiredis.h>

#include <core/dbg.h>

#include <dbcache/redis.h>

#define NUM_THREADS (10)

typedef struct thread_data_t {
        size_t            n;
        pthread_t         thread;
        redis_instance_t *inst;

} thread_data_t;

void *test_redis(void *data)
{
        thread_data_t *td = (thread_data_t *)data;

        redis_socket_t *sock = redis_get_socket(td->inst);
        if (sock == NULL) {
                printf("Could not obtain redis socket\n");
                redis_pool_destroy(td->inst);
                return NULL;
        }

        redisReply *reply;
        for (size_t i = 0; i < NUM_THREADS * 100; i++) {
                printf("[Thread %zu] redis command...\n", td->n);
                reply = (redisReply *)redis_command(sock, td->inst, "PING");
                if (reply) {
                        printf("[Thread %zu] PING: %s...\n", td->n, reply->str);
                        freeReplyObject(reply);
                }
                /* sleep(1); */
        }

        redis_release_socket(td->inst, sock);

        return td;
}

int main(void)
{
        conf_redis_t conf = {.host                        = sdsnew("127.0.0.1"),
                             .port                        = 6379,
                             .username                    = NULL,
                             .password                    = NULL,
                             .connect_timeout             = 10000,
                             .net_readwrite_timeout       = 5000,
                             .num_redis_socks             = 20,
                             .connect_failure_retry_delay = 1};

        redis_instance_t *inst = redis_pool_create(&conf);
        if (inst == NULL) {
                printf("Could not create redis pool\n");
                return EXIT_FAILURE;
        }

        thread_data_t threads[NUM_THREADS];

        for (int n = 0; n < NUM_THREADS; ++n) {
                threads[n].n    = n;
                threads[n].inst = inst;
                pthread_create(
                    &threads[n].thread, NULL, test_redis, &threads[n]);
        }

        for (int n = 0; n < NUM_THREADS; ++n)
                pthread_join(threads[n].thread, NULL);

        redis_pool_destroy(inst);
        return 0;
}
