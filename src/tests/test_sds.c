#undef NDEBUG
#include <string.h>

#include <core/minunit.h>
#include <core/sds.h>

/* static void sds_array_debug(const sds_array_s *sa) */
/* { */
/*     for (size_t i = 0; i < sds_array_len(sa); i++) { */
/*         debug("%zu: '%s'", i, sds_array_get(sa, i)); */
/*     } */
/*     debug("sa capacity: %zu", sa->capacity); */
/* } */

char *test_sds_array(void)
{
        sds_array_s *sa;
        sds          s;
        size_t       n = 200;

        s = sdsempty();
        mu_assert(s, "Error initializing sds string");
        sa = sds_array_alloc(10);
        mu_assert(sa, "Error initializing sds_array");

        trace("Prueba 1");
        for (size_t i = 0; i < n; i++) {
                sdsclear(s);
                s = sdscatprintf(s, "Hola: %zu", i);
                mu_assert(s, "Error creating sds string");
                sa = sds_array_add(sa, s);
                mu_assert(sa, "Error adding string %zu", i);
        }
        mu_assert(sds_array_len(sa) == n, "len should be 100");
        /* sds_array_debug(sa); */

        for (size_t i = 0; i < n; i++) {
                sdsclear(s);
                s = sdscatprintf(s, "Hola: %zu", i);
                mu_assert(s, "Error creating sds string");

                mu_assert(sdscmp(s, sds_array_get(sa, i)) == 0,
                          "'%s' != '%s",
                          s,
                          sds_array_get(sa, i));
        }

        sds_array_reset(sa);
        mu_assert(sds_array_len(sa) == 0, "sa len should be zero");

        sa = sds_array_add(sa, sdsnew("one value"));
        mu_assert(sa, "Error adding string 1");

        sa = sds_array_add(sa, sdsnew("two value"));
        mu_assert(sa, "Error adding string 2");
        /* sds_array_debug(sa); */

        sds_array_free(sa);
        sdsfree(s);

        return 0;
}

char *test_split(void)
{

        char *tests[] = {"",
                         "no_coma",
                         "una coma, y otra",
                         "y, i, acaba, en, coma, 0,",
                         NULL};
        int   n       = 0;
        int   i, j;
        sds  *splits;

        for (j = 0; tests[j]; j++) {
                debug("test with: '%s'", tests[j]);
                splits = sdssplitlen(tests[j], strlen(tests[j]), ", ", 2, &n);
                for (i = 0; i < n; i++) {
                        debug("\t%s", splits[i]);
                }
                sdsfreesplitres(splits, n);
        }

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_sds_array);
        mu_run_test(test_split);

        return NULL;
}

RUN_TESTS(all_tests)
