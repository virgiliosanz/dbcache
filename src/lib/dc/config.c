#include <core/dbg.h>
#include <core/memory.h>
#include <dc/config.h>
#include <hiredis.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdlib.h>
#include <unistd.h>

const char *conf_find_config_file(int argc, char *argv[])
{
    int opt;
    while ((opt = getopt(argc, argv, "i:")) != -1) {
        switch (opt) {
        case 'i':
            return optarg;

        case '?':
            printf("unknown option : %c\n", opt);
            break;
        }
    }

    char *conf_file;
    conf_file = getenv(DC_CONF_ENV_INIT_LUA);
    if (conf_file != NULL) return conf_file;

    return DC_CONF_DEFAULT_INIT_LUA;
}

dc_config_t *conf_load(const char *config_file)
{
    dc_redis_conf_t *redis = ALLOC_INIT(
        dc_redis_conf_t, {.host = "127.0.0.1", .port = 6379, .timeout = 2});

    dc_proxy_conf_t *proxy = ALLOC_INIT(dc_proxy_conf_t,
                                        {.listen_port   = 15210,
                                         .remote_host   = "127.0.0.1",
                                         .remote_port   = 1521,
                                         .read_timeout  = 5,
                                         .write_timeout = 5,
                                         .db_name       = "oracle",
                                         .db_version    = "xe21"});

    dc_config_t *cfg =
        ALLOC_INIT(dc_config_t, {.redis = redis, .proxy = proxy});

    debug("TODO: should read the conf from: %s", config_file);

    return cfg;
}

void conf_free(dc_config_t *cfg)
{
    ALLOC_FREE(cfg->redis);
    ALLOC_FREE(cfg->proxy);
    ALLOC_FREE(cfg);
}
