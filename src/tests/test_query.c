#undef NDEBUG

#include <string.h>

#include <core/minunit.h>

#include <dbcache/query.h>

#include "config_tests.h"

void print_query_info(const query_info_t *qi)
{
        trace("query: %s", qi->query);
        trace("normalized: %s", qi->normalized);

        char *type;
        switch (qi->type) {
        case QT_SELECT:
                type = "select";
                break;
        case QT_INSERT:
                type = "insert";
                break;
        case QT_UPDATE:
                type = "update";
                break;
        case QT_DELETE:
                type = "delete";
                break;
        case QT_CREATE:
                type = "create";
                break;
        case QT_ALTER:
                type = "alter";
                break;
        case QT_PROCEDURE:
                type = "procedure";
                break;
        case QT_UNKNOWN:
        default:
                type = "?";
                break;
        }
        trace("Type: (%d) %s", qi->type, type);
        trace("key: %s", qi->key);
        trace("fingerprint: %s", qi->fingerprint);
        trace("%zu tables:", sds_array_len(qi->tables));
        for (size_t i = 0; i < sds_array_len(qi->tables); i++) {
                trace("%s", sds_array_get(qi->tables, i));
        }
}

char *test_query(void)
{
        query_info_t   *qi;
        size_t          found      = 0;
        test_queries_t *test_query = test_queries;

        qi = query_info_alloc();

        while (test_query->query != 0) {
                query_parse(qi, test_query->query);
                print_query_info(qi);

                for (size_t i = 0; i < sds_array_len(qi->tables); i++) {
                        /* log_info("\t %s", qi.tables[i]); */
                        for (int j = 0; test_query->tables[j] != 0; j++) {
                                if (0 == strcmp(sds_array_get(qi->tables, i),
                                                test_query->tables[j])) {
                                        found++;
                                        break;
                                }
                        }
                }
                mu_assert(
                    found == sds_array_len(qi->tables),
                    "number of tables found differ -> found %zu != qi.n %zu",
                    found,
                    sds_array_len(qi->tables));

                found = 0;
                test_query++;
        }

        query_info_free(qi);
        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_query);

        return NULL;
}

RUN_TESTS(all_tests)
