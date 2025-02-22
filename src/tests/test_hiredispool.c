#undef NDEBUG

#include <pthread.h>
#include <time.h>
#include <unistd.h>

#include <core/dbg.h>
#include <hiredis.h>
#include <hiredispool/hiredispool.h>

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    redis_endpoint_t endpoints[4] = {{"127.0.0.1", 6379}};

    redis_config_t conf = {
        (redis_endpoint_t *)&endpoints,
        4,
        10000,
        5000,
        20,
        1,
    };

    redis_instance_t *inst;
    if (redis_pool_create(&conf, &inst) < 0) return -1;

    // sleep(5);

    redis_socket_t *sock;
    if ((sock = redis_get_socket(inst)) == NULL) {
        redis_pool_destroy(inst);
        return -1;
    }

    // sleep(5);

    redisReply *reply;
    if ((reply = (redisReply *)redis_command(sock, inst, "PING")) == NULL) {
        redis_release_socket(inst, sock);
        redis_pool_destroy(inst);
        return -1;
    }
    info("PING: %s", reply->str);
    freeReplyObject(reply);

    redis_release_socket(inst, sock);
    redis_pool_destroy(inst);
    return 0;
}
