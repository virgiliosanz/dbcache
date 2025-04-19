#include <pg_query.h>
#include <stdlib.h>

#include <core/dbg.h>

#include <common/config.h>
#include <common/lua.h>
#include <common/redis.h>

#include <proxy/proxy.h>

int main(int argc, char *argv[])
{
        config_s *cfg         = 0;
        char     *config_file = "etc/pgsql.lua";
        /*
	error_if(argc == 2, error,
		 "No lua configuration. Usage: %s config_file.lua", argv[0]);
  */
        if (argc == 2) {
                config_file = argv[1];
        }

        cfg = conf_load(config_file);
        error_if(cfg == NULL, error, "reading config from '%s'", config_file);

        proxy_serve(cfg);

        conf_free(cfg);
        pg_query_exit();
        return EXIT_SUCCESS;

error:
        conf_free(cfg);
        /* pg_query_exit(); */
        return EXIT_FAILURE;
}
