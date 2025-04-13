#undef NDEBUG
#define DEBUG_HERE

#include <stdint.h>
#include <string.h>

#include <sds.h>
#include <vendor/xxhash/xxhash.h> // from pg_query

#include <core/minunit.h>

#include "config_tests.h"

char *test_xhash(void)
{
        test_queries_s *q = test_queries;
        sds             s = sdsempty();
        while (q->query != 0) {
                XXH64_hash_t hash = XXH3_64bits(q->query, strlen(q->query));
                /* debug("%s", q->query); */
                trace("hash (int) = %zu", hash);
                trace("hash (hex) = %016lX", hash);

                mu_assert(hash != 0, "hash shouldn't be 0");

                sdsclear(s);
                s = sdscatprintf(s, "%016lX", hash);
                trace("sds = %s", s);

                q++;
        }

        sdsfree(s);
        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_xhash);

        return NULL;
}

RUN_TESTS(all_tests)
