#undef NDEBUG
#define DEBUG_HERE

#include <string.h>

#include <core/minunit.h>
#include <core/string.h>

static void dsa_trace(const dynamic_string_array_s *sa)
{
        for (ssize_t i = 0; i < dsa_len(sa); i++) {
                trace("%zu: '%s'", i, dsa_string_get(sa, i));
        }
        trace("sa in use: %zu", dsa_len(sa));
}

char *test_dsa(void)
{
        dynamic_string_array_s *sa;
        char                    s[1024];
        ssize_t                 n = 10;

        sa = dsa_alloc(5, 10);
        mu_assert(sa, "Error initializing dsa");

        trace("Prueba 1");
#define FMT "Hola: %zu"
        for (ssize_t i = 0; i < n; i++) {
                /* trace(FMT, i); */
                sprintf(s, FMT, i);
                dsa_push(sa, s, strlen(s));
        }
        mu_assert(dsa_len(sa) == n, "len should be %zu", n);
        dsa_trace(sa);

        for (ssize_t i = 0; i < n; i++) {
                sprintf(s, FMT, i);

                mu_assert(strcmp(s, dsa_string_get(sa, i)) == 0, "'%s' != '%s'",
                          s, dsa_string_get(sa, i));
        }
        dsa_reset(sa);
        mu_assert(dsa_len(sa) == 0, "sa len should be zero");

#undef FMT
#define FMT "Hola ! Hola: %zu"

        trace("Prueba 2");
        n *= 2;
        for (ssize_t i = 0; i < n; i++) {
                /* trace(FMT, i); */
                sprintf(s, FMT, i);
                dsa_push(sa, s, strlen(s));
        }
        mu_assert(dsa_len(sa) == n, "len should be %zu", n);
        dsa_trace(sa);

        for (ssize_t i = 0; i < n; i++) {
                sprintf(s, FMT, i);

                mu_assert(strcmp(s, dsa_string_get(sa, i)) == 0, "'%s' != '%s'",
                          s, dsa_string_get(sa, i));
        }
        dsa_reset(sa);
        mu_assert(dsa_len(sa) == 0, "sa len should be zero");

#undef FMT
#define FMT "Hola: %zu"
        trace("Prueba 3");
        n /= 4;
        for (ssize_t i = 0; i < n; i++) {
                /* trace(FMT, i); */
                sprintf(s, FMT, i);
                dsa_push(sa, s, strlen(s));
        }
        mu_assert(dsa_len(sa) == n, "len should be %zu", n);
        dsa_trace(sa);

        for (ssize_t i = 0; i < n; i++) {
                sprintf(s, FMT, i);

                mu_assert(strcmp(s, dsa_string_get(sa, i)) == 0, "'%s' != '%s'",
                          s, dsa_string_get(sa, i));
        }

        char *ss = dsa_join(sa, ", ");
        mu_assert(ss, "should not be NULL");
        trace("join: '%s'", ss);
        free(ss);

        dsa_reset(sa);
        mu_assert(dsa_len(sa) == 0, "sa len should be zero");
#undef FMT

        ss = dsa_join(sa, ", ");
        mu_assert(ss == NULL, "should not be NULL");

        dsa_free(sa);

        return 0;
}

char *test_string_dup(void)
{
        dynamic_string_array_s *sa;
        char                    s[1024];
        ssize_t                 n = 10;

        sa = dsa_alloc(5, 10);
        mu_assert(sa, "Error initializing dsa");

        const char fmt[] = "This is just a test!!! but the number %zu";
        for (ssize_t i = 0; i < n; i++) {
                sprintf(s, fmt, i);
                dsa_push(sa, s, strlen(s));
        }

        // dsa_s *sa2 = dsa_alloc(5, 10);
        dynamic_string_array_s *sa2 = dsa_alloc(5, 10);
        mu_assert(sa, "Error initializing dsa");

        dsa_dup(sa2, sa);

        trace("Checking if the strings differ");
        for (ssize_t i = 0; i < dsa_len(sa); i++) {
                trace("test %zu", i);
                mu_assert(strcmp(dsa_string_get(sa, i),
                                 dsa_string_get(sa2, i)) == 0,
                          "strigns differ");
        }
        dsa_free(sa);
        dsa_free(sa2);

        return 0;
}

char *test_split(void)
{
        char *tests[] = { "", "no_coma", "una coma, y otra",
                          "y, i, acaba, en, coma, 0, ", NULL };

        dynamic_string_array_s *sa = dsa_alloc(10, 10);

        for (ssize_t j = 0; tests[j]; j++) {
                trace("-------------------------");
                trace("test with: '%s'", tests[j]);
                dsa_split(sa, tests[j], ",");

                trace("strings found: ");
                for (ssize_t i = 0; i < dsa_len(sa); i++) {
                        trace("\t'%s'", dsa_string_get(sa, i));
                }

                if (dsa_len(sa) > 1) {
                        char *s = dsa_join(sa, ",");
                        mu_assert(strcmp(s, tests[j]) == 0,
                                  "strings differ...");
                        free(s);
                }
                dsa_reset(sa);
        }

        dsa_free(sa);

        return 0;
}

char *test_ds(void)
{
        ssize_t           n = 10;
        dynamic_string_s *s = ds_alloc(n);
        mu_assert(ds_len(s) == 0, "string length should be zero: %zd",
                  ds_len(s));
        mu_assert(ds_capacity(s) == n, "String should %zd but is %zd", n,
                  ds_capacity(s));

        ds_free(s);
        const char *test = "prueba %zd!!";
        s                = ds_strcpy_alloc(test);
        mu_assert(strcmp(test, ds_str(s)) == 0, "Strings differ: '%s' != '%s'",
                  test, ds_str(s));
        mu_assert((ssize_t)strlen(test) == ds_len(s),
                  "size of strings differ %zd != %zd", strlen(test), ds_len(s));
        ds_free(s);

        s = ds_printf_alloc(test, n);
        trace("s: '%s' %zd %zd", ds_str(s), ds_len(s), ds_capacity(s));

        dynamic_string_s *s2 = ds_alloc(n);
        ds_printf(s2, test, n);
        mu_assert(ds_cmp(s, s2) == 0, "Strings differ (%zd) '%s' != (%zd) '%s'",
                  ds_len(s), ds_str(s), ds_len(s2), ds_str(s2));
        trace("s2: '%s' %zd %zd", ds_str(s2), ds_len(s2), ds_capacity(s2));

        dynamic_string_s *s3 = ds_alloc(n);
        ds_strcat(s3, ds_str(s2));
        mu_assert(ds_cmp(s3, s2) == 0,
                  "Strings differ (%zd) '%s' != (%zd) '%s'", ds_len(s3),
                  ds_str(s3), ds_len(s2), ds_str(s2));

        ds_reset(s3);
        mu_assert(ds_len(s3) == 0, "s2 should be zero: %zd", ds_len(s3));

        ds_strcpy(s3, ds_str(s2));
        mu_assert(ds_cmp(s3, s2) == 0,
                  "Strings differ (%zd) '%s' != (%zd) '%s'", ds_len(s3),
                  ds_str(s3), ds_len(s2), ds_str(s2));

        ds_free(s3);
        ds_free(s2);
        ds_free(s);
        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_dsa);
        mu_run_test(test_string_dup);
        mu_run_test(test_split);
        mu_run_test(test_ds);

        return NULL;
}

RUN_TESTS(all_tests)
