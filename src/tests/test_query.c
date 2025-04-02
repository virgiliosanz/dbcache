#undef NDEBUG

#include <pg_query.h>
#include <string.h>

#include <core/minunit.h>

#include <dbcache/query.h>

#include "sql_queries.h"

void print_query_info(const query_s *qi) {
  /*
         trace("QUERY: \n%s", qi->query);
         trace("NORMALIZED: \n%s", qi->normalized);
  */
  trace("Type: (%d) %s", qi->type, QUERY_TYPE_TO_STRING[qi->type]);
  trace("key: %s", qi->key);
  trace("fingerprint: %s", qi->fingerprint);
  trace("tables num %zu:", dsa_len(qi->tables));
  for (size_t i = 0; i < dsa_len(qi->tables); i++) {
    trace("\t #%zu: %s", i, dsa_string_get(qi->tables, i));
  }
}

char *test_query(void) {
  size_t found = 0;
  test_queries_s *test_query = test_queries;

  query_s *qi = query_alloc();
  query_s *qi2 = query_alloc();

  for (size_t k = 0; test_queries[k].query; k++) {
    debug("========================================= TEST %zu "
          "===================================",
          k);
    test_query = &test_queries[k];
    debug("%s", test_query->query);
    debug("--------------------------------------------------------------");
    query_parse(qi, test_query->query, NULL);
    print_query_info(qi);

    for (size_t i = 0; i < dsa_len(qi->tables); i++) {
      info("\t %zu: %s", i, dsa_string_get(qi->tables, i));
      for (int j = 0; test_query->tables[j] != 0; j++) {
        if (0 == strcmp(dsa_string_get(qi->tables, i), test_query->tables[j])) {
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

    for (size_t i = 0; i < dsa_len(qi->tables); i++) {
      debug("checking %zu", i);
      debug("checking qi table %s", dsa_string_get(qi->tables, i));
      debug("checking qi2 table %s", dsa_string_get(qi2->tables, i));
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

char *test_index(void) {
  int found;
  const char *q;

  for (size_t i = 0; test_queries[i].query != NULL; i++) {
    q = test_queries[i].query;
    found = query_find_sql(q, strlen(q));

    debug("%zu -> pos: %d %c", i, found, found != -1 ? q[found] : '-');
  }

  const char *test = "Aquí no hay ni una sóla query....";
  found = query_find_sql(test, strlen(test));
  debug("pos: %d for: '%s': %c", found, test, found != -1 ? test[found] : '-');
  mu_assert(found < 0, "No debería encontrar nada: %d", found);

  const char *test2 = "Aquí no hay un select y un insert query....";
  found = query_find_sql(test2, strlen(test2));
  debug("pos: %d for: '%s': %c", found, test2,
        found != -1 ? test2[found] : '-');
  mu_assert(found == 16, "Debería encontrar el select en la pos 15 : %d",
            found);

  const char *test3 = "Aquí no hay un selecty, pero si un insert query....";
  found = query_find_sql(test3, strlen(test2));
  debug("pos: %d for: '%s': %c", found, test3,
        found != -1 ? test3[found] : '-');
  mu_assert(found == 36, "Debería encontrar el insert en la pos 36 : %d",
            found);

  const char *test4 =
      "Aquí no hay selectni insertuna updatesóla deletequery....";
  found = query_find_sql(test4, strlen(test4));
  debug("pos: %d for: '%s': %c", found, test4,
        found != -1 ? test4[found] : '-');
  mu_assert(found < 0, "No debería encontrar nada: %d", found);

  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_query);
  mu_run_test(test_index);

  pg_query_exit();
  return NULL;
}

RUN_TESTS(all_tests)
