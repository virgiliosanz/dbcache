#undef NDEBUG
#define DEBUG_HERE

#include <core/minunit.h>

#include <dbcache/config.h>

char *lua_file = "etc/test/test_db.lua";

static char *test_config(void)
{
        config_s *cfg = conf_load(lua_file);
        mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);
        config_to_log(cfg);
        conf_free(cfg);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_config);
        return NULL;
}

RUN_TESTS(all_tests)
