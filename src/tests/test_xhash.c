#undef NDEBUG
#include "config_tests.h"
#include <core/minunit.h>
#include <sds.h>
#include <stdint.h>
#include <string.h>
#include <vendor/xxhash/xxhash.h> // from pg_query

char *test_xhash(void)
{
    test_queries_t *q = test_queries;
    sds             s = sdsempty();
    while (q->query != 0) {
        XXH64_hash_t hash = XXH3_64bits(q->query, strlen(q->query));
        /* debug("%s", q->query); */
        debug("hash (int) = %zu", hash);
        debug("hash (hex) = %016lX", hash);

        mu_assert(hash != 0, "hash shouldn't be 0");

        sdsclear(s);
        s = sdscatprintf(s, "%016lX", hash);
        debug("sds = %s", s);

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
