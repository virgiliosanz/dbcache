
#undef NDEBUG
#include <core/arrays.h>
#include <core/minunit.h>
#include <sds.h>
#include <stdint.h>
#include <string.h>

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

    debug("Creating array");
    for (i = 0; i < N; i++) {
        s = sdscatprintf(sdsempty(), "Hola %zu", i);
        c = ALLOC_INIT(complex_t, {.pos = i, .s = s});

        /* debug("array push - %zu n=%zu m=%zu '%s'", i, ca.n, ca.m, s); */
        array_push(ca, c);
    }

    debug("Checking contents");
    for (i = 0; i < array_size(ca); i++) {
        sdsclear(s);
        s = sdscatprintf(s, "Hola %zu", i);
        c = array_at(ca, i);
        mu_assert(sdscmp(s, c->s) == 0, "Items differ: '%s' '%s'", s, c->s);
    }

    debug("n = %zu m=%zu", array_size(ca), array_max(ca));

    array_reset(ca);
    debug("Creating array");
    for (i = 0; i < M; i++) {
        s = sdscatprintf(sdsempty(), "Adios %zu", i);
        c = ALLOC_INIT(complex_t, {.pos = i, .s = s});
        array_push(ca, c);
    }

    debug("Checking contents");
    for (i = 0; i < array_size(ca); i++) {
        sdsclear(s);
        s = sdscatprintf(s, "Adios %zu", i);
        c = array_at(ca, i);
        mu_assert(sdscmp(s, c->s) == 0, "Items differ: '%s' '%s'", s, c->s);
    }
    debug("n = %zu m=%zu", array_size(ca), array_max(ca));

error:
    debug("Free memory - m = %zu n = %zu", ca.m, ca.n);
    array_free_all(ca, complex_free);
    free(s);
    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_array);

    return NULL;
}

RUN_TESTS(all_tests)
