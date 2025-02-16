#undef NDEBUG
#include "config_tests.h"
#include <core/minunit.h>
#include <pg_query.h>
#include <string.h>

char *test_normalize(void)
{
    PgQueryNormalizeResult result;
    test_queries_t        *test_query = test_queries;
    while (test_query->query != 0) {
        result = pg_query_normalize(test_query->query);
        mu_assert(!result.error,
                  "error: %s at %d",
                  result.error->message,
                  result.error->cursorpos);

        log_info("normalized_query: '%s'", result.normalized_query);

        pg_query_free_normalize_result(result);
        test_query++;
    }

    return 0;
}

char *test_fingerprint(void)
{
    PgQueryFingerprintResult result;
    test_queries_t          *test_query = test_queries;
    while (test_query->query != 0) {
        result = pg_query_fingerprint(test_query->query);
        mu_assert(!result.error,
                  "error: %s at %d",
                  result.error->message,
                  result.error->cursorpos);

        log_info("fingerprint_query: '%s'", result.fingerprint_str);

        pg_query_free_fingerprint_result(result);
        test_query++;
    }
    return 0;
}

char *test_parse(void)
{
    PgQueryParseResult result;
    test_queries_t    *test_query = test_queries;
    while (test_query->query != 0) {
        result = pg_query_parse(test_query->query);

        mu_assert(!result.error,
                  "error: %s at %d",
                  result.error->message,
                  result.error->cursorpos);
        log_info("%s", result.parse_tree);

        pg_query_free_parse_result(result);

        test_query++;
    }

    return 0;
}

char *test_split(void)
{
    PgQuerySplitResult result;
    test_queries_t    *test_query = test_queries;
    while (test_query->query != 0) {
        result = pg_query_split_with_parser(test_query->query);

        mu_assert(!result.error,
                  "error: %s at %d",
                  result.error->message,
                  result.error->cursorpos);

        log_info("n staments: %d", result.n_stmts);

        char *buf = malloc(100);
        for (int i = 0; i < result.n_stmts; i++) {
            char *newbuf = malloc(100);
            int   nbytes = snprintf(newbuf,
                                  100,
                                  "%sloc=%d,len=%d;",
                                  buf,
                                  result.stmts[i]->stmt_location,
                                  result.stmts[i]->stmt_len);
            if (nbytes < 0 || nbytes >= 100) {
                return "Failed to run snprintf";
            }
            free(buf);
            buf = newbuf;
        }
        // Drop trailing ;
        if (strlen(buf) > 0 && buf[strlen(buf) - 1] == ';')
            buf[strlen(buf) - 1] = '\0';
        log_info("Buf: >%s<", buf);

        free(buf);
        pg_query_free_split_result(result);

        test_query++;
    }

    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_normalize);
    mu_run_test(test_fingerprint);
    mu_run_test(test_parse);
    mu_run_test(test_split);

    return NULL;
}

RUN_TESTS(all_tests)
