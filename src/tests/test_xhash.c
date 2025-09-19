#undef NDEBUG
#include <minunit.h>

#include <stdint.h>
#include <string.h>

// #include <vendor/xxhash/xxhash.h> // from pg_query
#include <xxhash/xxhash.h>

#include "sql_queries.h"

char *test_xhash(void)
{
        test_queries_s *q = test_queries;
        while (q->query != 0) {
                XXH64_hash_t hash = XXH3_64bits(q->query, strlen(q->query));
                mu_assert(hash != 0, "hash shouldn't be 0");
                /* debug("%s", q->query); */
                trace("hash (int) = %llu", hash);
                trace("hash (hex) = %016llx", hash);
                q++;
        }

        return 0;
}

char *test_xhash2(void)
{
        test_queries_s *q = test_queries;
        while (q->query != 0) {
                uint64_t hash = XXH64(q->query, strlen(q->query), 0);
                mu_assert(hash != 0, "hash shouldn't be 0");

                /* debug("%s", q->query); */
                trace("hash (int) = %llu", hash);
                trace("hash (hex) = %016llx", hash);

                q++;
        }

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_xhash);
        mu_run_test(test_xhash2);

        return NULL;
}

RUN_TESTS(all_tests)
