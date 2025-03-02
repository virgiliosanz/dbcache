#undef NDEBUG

#include <stdint.h>
#include <string.h>

#include <sds.h>

#include <core/arrays.h>
#include <core/minunit.h>

typedef struct complex {
        int pos;
        sds s;
} complex_t;

void complex_free(complex_t *c)
{
        if (!c) {
                return;
        }
        sdsfree(c->s);

        free(c);
        c = 0;
}

char *test_array(void)
{
        size_t N = 100, M = 250, i = 0;
        sds    s;

        complex_t *c = 0;
        array_define(complex_t *) ca;
        array_init(complex_t *, ca, 100);

        trace("Creating array");
        for (i = 0; i < N; i++) {
                s = sdscatprintf(sdsempty(), "Hola %zu", i);
                c = ALLOC_INIT(complex_t, {.pos = i, .s = s});

                /* trace("array push - %zu n=%zu m=%zu '%s'", i, ca.n, ca.m, s);
                 */
                array_push(ca, c);
        }

        trace("Checking contents");
        for (i = 0; i < array_size(ca); i++) {
                sdsclear(s);
                s = sdscatprintf(s, "Hola %zu", i);
                c = array_at(ca, i);
                mu_assert(
                    sdscmp(s, c->s) == 0, "Items differ: '%s' '%s'", s, c->s);
        }

        trace("n = %zu m=%zu", array_size(ca), array_max(ca));

        array_reset(ca);
        trace("Creating array");
        for (i = 0; i < M; i++) {
                s = sdscatprintf(sdsempty(), "Adios %zu", i);
                c = ALLOC_INIT(complex_t, {.pos = i, .s = s});
                array_push(ca, c);
        }

        trace("Checking contents");
        for (i = 0; i < array_size(ca); i++) {
                sdsclear(s);
                s = sdscatprintf(s, "Adios %zu", i);
                c = array_at(ca, i);
                mu_assert(
                    sdscmp(s, c->s) == 0, "Items differ: '%s' '%s'", s, c->s);
        }
        trace("n = %zu m=%zu", array_size(ca), array_max(ca));

error:
        trace("Free memory - m = %zu n = %zu", ca.m, ca.n);
        array_free_all(ca, complex_free);
        return 0;
}

typedef enum direction {
        DIRECTION_UNKNOWN,
        DIRECTION_SERVER,
        DIRECTION_CLIENT
} direction_t;

char *test_directions(void)
{
        array_define(direction_t) ca;
        array_init(direction_t, ca, 4);

        for (size_t i = 0; i < 10; i++) {
                array_push(ca, DIRECTION_SERVER);
                array_push(ca, DIRECTION_CLIENT);
        }

        for (size_t i = 0; i < array_size(ca); i += 2) {
                mu_assert(array_at(ca, i) == DIRECTION_SERVER,
                          "directions differ: %d <> %d",
                          array_at(ca, i),
                          DIRECTION_SERVER);
                mu_assert(array_at(ca, i + 1) == DIRECTION_CLIENT,
                          "directions differ: %d <> %d",
                          array_at(ca, i + 1),
                          DIRECTION_CLIENT);
                trace("%zu = %d - %zu = %d",
                      i,
                      array_at(ca, i),
                      i + 1,
                      array_at(ca, i + 1));
        }
        trace("size = %zu capacity = %zu", array_size(ca), array_max(ca));

        return 0;
error:
        return "Error in kvec";
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_array);
        mu_run_test(test_directions);

        return NULL;
}

RUN_TESTS(all_tests)
