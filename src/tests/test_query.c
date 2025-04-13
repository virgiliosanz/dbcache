#undef NDEBUG
#define DEBUG_HERE

#include <ctype.h>
#include <pg_query.h>
#include <string.h>

#include <core/minunit.h>

#include <dbcache/query.h>

/* #include "sql_queries.h" */
#include "config_tests.h"

static int find_sql(const char *buff, size_t len)
{
        error_if(!buff, error, DBC_ERR_NULL_PTR);
        const char SQLS[7][7] = { { 's', 'e', 'l', 'e', 'c', 't', ' ' },
                                  { 'i', 'n', 's', 'e', 'r', 't', ' ' },
                                  { 'u', 'p', 'd', 'a', 't', 'e', ' ' },
                                  { 'd', 'e', 'l', 'e', 't', 'e', ' ' },
                                  { 'c', 'r', 'e', 'a', 't', 'e', ' ' },
                                  { 'a', 'l', 't', 'e', 'r', ' ' },
                                  { 'd', 'r', 'o', 'p', ' ' } };

        int i = 0;
        int j = -1;

        int  new_j;
        char c;
        for (size_t pos = 0; pos < len; pos++) {
                new_j = j + 1;
                c     = tolower(buff[pos]);

                // trace("i: %d j: %d pos: %c", i, j, c);

                if (new_j == 0) {
                        // At the beggining look for the first letter
                        switch (c) {
                        case 's': // select
                                i = 0;
                                j = new_j;
                                break;
                        case 'i': // insert
                                i = 1;
                                j = new_j;
                                break;
                        case 'u': // update
                                i = 2;
                                j = new_j;
                                break;
                        case 'd': // delete / drop
                                i = 3;
                                j = new_j;
                                break;
                        case 'c': // create
                                i = 4;
                                j = new_j;
                                break;
                        case 'a': // alter
                                i = 5;
                                j = new_j;
                                break;
                        }
                } else {
                        // manage the case for drop/delete
                        if (i == 3 && j == 0 && (c == 'r')) {
                                i = 6;
                                j = 1;
                        } else {
                                // If we are in a particular stmt look for next
                                if (c == SQLS[i][new_j]) {
                                        // If found update position
                                        j = new_j;
                                } else {
                                        // If not reset
                                        i = 0;
                                        j = -1;
                                }

                                // If there is an space we have finished
                                if (j != -1 && SQLS[i][j] == ' ') {
                                        /* return i; */
                                        return pos - j;
                                }
                        }
                }
        }

error:
        return -1;
}
void print_query_info(const query_s *qi)
{
        /*
               trace("QUERY: \n%s", qi->query);
               trace("NORMALIZED: \n%s", qi->normalized);
        */
        trace("Type: (%d) %s", qi->type, query_type_str(qi->type));
        trace("key: %s", qi->key);
        trace("fingerprint: %s", qi->fingerprint);
        trace("tables num %zu:", dsa_len(qi->tables));
        for (ssize_t i = 0; i < dsa_len(qi->tables); i++) {
                trace("\t #%zu: %s", i, dsa_string_get(qi->tables, i));
        }
}

char *test_query(void)
{
        ssize_t         found      = 0;
        test_queries_s *test_query = test_queries;

        query_s *qi  = query_alloc();
        query_s *qi2 = query_alloc();

        for (size_t k = 0; test_queries[k].query; k++) {
                trace("========================================= TEST %zu "
                      "===================================",
                      k);
                test_query = &test_queries[k];
                trace("%s", test_query->query);
                trace("--------------------------------------------------------"
                      "------");
                query_parse(qi, test_query->query, NULL);
                print_query_info(qi);

                for (ssize_t i = 0; i < dsa_len(qi->tables); i++) {
                        info("\t %zu: %s", i, dsa_string_get(qi->tables, i));
                        for (int j = 0; test_query->tables[j] != 0; j++) {
                                if (0 == strcmp(dsa_string_get(qi->tables, i),
                                                test_query->tables[j]))
                                {
                                        found++;
                                        break;
                                }
                        }
                }

                mu_assert(found == dsa_len(qi->tables),
                          "number of tables found differ -> found %zu "
                          "!= qi.n %zu",
                          found, dsa_len(qi->tables));

                query_dup(qi2, qi);
                mu_assert(qi->type == qi2->type, "types differ");

                mu_assert(strcmp(qi->query, qi2->query) == 0, "querys differ");
                mu_assert(qi->query_len == qi2->query_len, "query len differ");

                mu_assert(strcmp(qi->normalized, qi2->normalized) == 0,
                          "normalizeds differ");
                mu_assert(qi->normalized_len == qi2->query_len, "types differ");

                mu_assert(strcmp(qi->key, qi2->key) == 0, "keys differ");
                mu_assert(strcmp(qi->fingerprint, qi2->fingerprint) == 0,
                          "fingerprints differ");

                for (ssize_t i = 0; i < dsa_len(qi->tables); i++) {
                        trace("checking %zu", i);
                        trace("checking qi table %s",
                              dsa_string_get(qi->tables, i));
                        trace("checking qi2 table %s",
                              dsa_string_get(qi2->tables, i));
                        mu_assert(strcmp(dsa_string_get(qi->tables, i),
                                         dsa_string_get(qi2->tables, i)) == 0,
                                  "tables differ");
                }

                found = 0;
                test_query++;
        }

        query_free(qi2);
        query_free(qi);
        trace("==========================================================");
        return 0;
}

char *test_index(void)
{
        int         found;
        const char *q;

        for (size_t i = 0; test_queries[i].query != NULL; i++) {
                q     = test_queries[i].query;
                found = find_sql(q, strlen(q));

                trace("%zu -> pos: %d %c", i, found,
                      found != -1 ? q[found] : '-');
        }

        const char *test = "Aquí no hay ni una sóla query....";
        found            = find_sql(test, strlen(test));
        trace("pos: %d for: '%s': %c", found, test,
              found != -1 ? test[found] : '-');
        mu_assert(found < 0, "No debería encontrar nada: %d", found);

        const char *test2 = "Aquí no hay un select y un insert query....";
        found             = find_sql(test2, strlen(test2));
        trace("pos: %d for: '%s': %c", found, test2,
              found != -1 ? test2[found] : '-');
        mu_assert(found == 16, "Debería encontrar el select en la pos 15 : %d",
                  found);

        const char *test3 =
                "Aquí no hay un selecty, pero si un insert query....";
        found = find_sql(test3, strlen(test2));
        trace("pos: %d for: '%s': %c", found, test3,
              found != -1 ? test3[found] : '-');
        mu_assert(found == 36, "Debería encontrar el insert en la pos 36 : %d",
                  found);

        const char *test4 =
                "Aquí no hay selectni insertuna updatesóla deletequery....";
        found = find_sql(test4, strlen(test4));
        trace("pos: %d for: '%s': %c", found, test4,
              found != -1 ? test4[found] : '-');
        mu_assert(found < 0, "No debería encontrar nada: %d", found);

        const char *test5 =
                "UPDATE \"Orders\" SET \"TotalAmount\"=557.24 WHERE "
                "\"Orders\".\"OrderID\" = '01JQYMC0Y2HZ0314YY79M233AS'";
        found = find_sql(test5, strlen(test5));
        trace("pos: %d for: '%s': %c", found, test5,
              found != -1 ? test5[found] : '-');
        mu_assert(found == 0, "debería encontrar update in pos 0 -> %d", found);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_query);
        mu_run_test(test_index);

        pg_query_exit();
        return NULL;
}

RUN_TESTS(all_tests)
