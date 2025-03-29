#undef NDEBUG

#include <pg_query.h>
#include <string.h>

#include <core/minunit.h>

#include <dbcache/query.h>

#include "config_tests.h"

void print_query_info(const query_s *qi) {
  /*
         trace("QUERY: \n%s", qi->query);
         trace("NORMALIZED: \n%s", qi->normalized);
  */
  trace("Type: (%d) %s", qi->type, QUERY_TYPE_TO_STRING[qi->type]);
  trace("key: %s", qi->key);
  trace("fingerprint: %s", qi->fingerprint);
  trace("tables num %zu", string_stack_len(qi->tables));
  for (size_t i = 0; i < string_stack_len(qi->tables); i++) {
    trace("tabla #%zu", i);
    trace("%s", string_stack_get(qi->tables, i));
  }
}

char *test_query(void) {
  size_t found = 0;
  test_queries_s *test_query = test_queries;

  query_s *qi = query_info_alloc();
  query_s *qi2 = query_info_alloc();

  for (size_t k = 0; test_queries[k].query; k++) {
    debug("========================================= TEST %zu "
          "===================================",
          k);
    test_query = &test_queries[k];
    query_parse(qi, test_query->query, NULL);
    print_query_info(qi);

    for (size_t i = 0; i < string_stack_len(qi->tables); i++) {
      /* log_info("\t %s", qi.tables[i]); */
      for (int j = 0; test_query->tables[j] != 0; j++) {
        if (0 ==
            strcmp(string_stack_get(qi->tables, i), test_query->tables[j])) {
          found++;
          break;
        }
      }
    }
    mu_assert(found == string_stack_len(qi->tables),
              "number of tables found differ -> found %zu "
              "!= qi.n %zu",
              found, string_stack_len(qi->tables));

    query_info_dup(qi2, qi);
    mu_assert(qi->type == qi2->type, "types differ");

    mu_assert(strcmp(qi->query, qi2->query) == 0, "querys differ");
    mu_assert(qi->query_len == qi2->query_len, "query len differ");

    mu_assert(strcmp(qi->normalized, qi2->normalized) == 0,
              "normalizeds differ");
    mu_assert(qi->normalized_len == qi2->query_len, "types differ");

    mu_assert(strcmp(qi->key, qi2->key) == 0, "keys differ");
    mu_assert(strcmp(qi->fingerprint, qi2->fingerprint) == 0,
              "fingerprints differ");

    for (size_t i = 0; i < string_stack_len(qi->tables); i++) {
      debug("checking %zu", i);
      debug("checking qi table %s", string_stack_get(qi->tables, i));
      debug("checking qi2 table %s", string_stack_get(qi2->tables, i));
      mu_assert(strcmp(string_stack_get(qi->tables, i),
                       string_stack_get(qi2->tables, i)) == 0,
                "tables differ");
    }

    found = 0;
    test_query++;
    trace("================================================"
          "====");
  }

  query_info_free(qi2);
  query_info_free(qi);
  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_query);

  pg_query_exit();
  return NULL;
}

RUN_TESTS(all_tests)
