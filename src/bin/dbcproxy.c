#include <pg_query.h>
#include <stdlib.h>

#include <core/dbg.h>

#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <dbcache/proxy.h>
#include <dbcache/redis.h>

int main(int argc, char *argv[])
{
        redis_instance_s *inst = 0;
        config_s         *cfg  = 0;

        char *config_file = "etc/pgsql.lua";
        /* check( */
        /*     argc == 2, "No lua configuration. Usage: %s config_file.lua",
         * argv[0]); */
        if (argc == 2) {
                config_file = argv[1];
        }

        cfg = conf_load(config_file);
        error_if(cfg == NULL, error, "reading config from '%s'", config_file);

        inst = redis_pool_create(&cfg->redis);
        error_if(inst == NULL, error, "creating redis pool");

        proxy_serve(cfg, inst);

        conf_free(cfg);
        redis_pool_destroy(inst);

        /* pg_query_exit(); */

        return EXIT_SUCCESS;

error:
        conf_free(cfg);
        redis_pool_destroy(inst);
        /* pg_query_exit(); */
        return EXIT_FAILURE;
}
