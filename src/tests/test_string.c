#undef NDEBUG
#include <string.h>

#include <core/minunit.h>
#include <core/string.h>

static void dsa_debug(const dynamic_string_array_s *sa) {
  for (size_t i = 0; i < dsa_len(sa); i++) {
    debug("%zu: '%s'", i, dsa_string_get(sa, i));
  }
  debug("sa in use: %zu", dsa_len(sa));
}

char *test_dsa(void) {
  dynamic_string_array_s *sa;
  char s[1024];
  size_t n = 10;

  sa = dsa_alloc(5, 10);
  mu_assert(sa, "Error initializing dsa");

  trace("Prueba 1");
#define FMT "Hola: %zu"
  for (size_t i = 0; i < n; i++) {
    /* debug(FMT, i); */
    sprintf(s, FMT, i);
    sa = dsa_push(sa, s, strlen(s));
  }
  mu_assert(dsa_len(sa) == n, "len should be %zu", n);
  dsa_debug(sa);

  for (size_t i = 0; i < n; i++) {
    sprintf(s, FMT, i);

    mu_assert(strcmp(s, dsa_string_get(sa, i)) == 0, "'%s' != '%s'", s,
              dsa_string_get(sa, i));
  }
  dsa_reset(sa);
  mu_assert(dsa_len(sa) == 0, "sa len should be zero");

#undef FMT
#define FMT "Hola ! Hola: %zu"

  trace("Prueba 2");
  n *= 2;
  for (size_t i = 0; i < n; i++) {
    /* debug(FMT, i); */
    sprintf(s, FMT, i);
    sa = dsa_push(sa, s, strlen(s));
  }
  mu_assert(dsa_len(sa) == n, "len should be %zu", n);
  dsa_debug(sa);

  for (size_t i = 0; i < n; i++) {
    sprintf(s, FMT, i);

    mu_assert(strcmp(s, dsa_string_get(sa, i)) == 0, "'%s' != '%s'", s,
              dsa_string_get(sa, i));
  }
  dsa_reset(sa);
  mu_assert(dsa_len(sa) == 0, "sa len should be zero");

#undef FMT
#define FMT "Hola: %zu"
  trace("Prueba 3");
  n /= 4;
  for (size_t i = 0; i < n; i++) {
    /* debug(FMT, i); */
    sprintf(s, FMT, i);
    sa = dsa_push(sa, s, strlen(s));
  }
  mu_assert(dsa_len(sa) == n, "len should be %zu", n);
  dsa_debug(sa);

  for (size_t i = 0; i < n; i++) {
    sprintf(s, FMT, i);

    mu_assert(strcmp(s, dsa_string_get(sa, i)) == 0, "'%s' != '%s'", s,
              dsa_string_get(sa, i));
  }

  char *ss = dsa_join(sa, ", ");
  mu_assert(ss, "should not be NULL");
  debug("join: '%s'", ss);
  free(ss);

  dsa_reset(sa);
  mu_assert(dsa_len(sa) == 0, "sa len should be zero");
#undef FMT

  ss = dsa_join(sa, ", ");
  mu_assert(ss == NULL, "should not be NULL");

  dsa_free(sa);

  return 0;
}

char *test_string_dup(void) {
  dynamic_string_array_s *sa;
  char s[1024];
  size_t n = 10;

  sa = dsa_alloc(5, 10);
  mu_assert(sa, "Error initializing dsa");

  const char fmt[] = "This is just a test!!! but the number %zu";
  for (size_t i = 0; i < n; i++) {
    sprintf(s, fmt, i);
    dsa_push(sa, s, strlen(s));
  }

  // dsa_s *sa2 = dsa_alloc(5, 10);
  dynamic_string_array_s *sa2 = 0;
  mu_assert(sa, "Error initializing dsa");

  sa2 = dsa_dup(sa2, sa);
  mu_assert(sa2, "Error duplicating dsa");
  debug("Checking if the strings differ");
  for (size_t i = 0; i < dsa_len(sa); i++) {
    debug("test %zu", i);
    mu_assert(strcmp(dsa_string_get(sa, i), dsa_string_get(sa2, i)) == 0,
              "strigns differ");
  }
  dsa_free(sa);
  dsa_free(sa2);

  return 0;
}

char *test_split(void) {

  char *tests[] = {"", "no_coma", "una coma, y otra",
                   "y, i, acaba, en, coma, 0, ", NULL};

  dynamic_string_array_s *sa = dsa_alloc(10, 10);

  for (size_t j = 0; tests[j]; j++) {
    debug("-------------------------");
    debug("test with: '%s'", tests[j]);
    dsa_split(sa, tests[j], ",");

    debug("strings found: ");
    for (size_t i = 0; i < dsa_len(sa); i++) {
      debug("\t'%s'", dsa_string_get(sa, i));
    }

    if (dsa_len(sa) > 1) {
      char *s = dsa_join(sa, ",");
      mu_assert(strcmp(s, tests[j]) == 0, "strings differ...");
      free(s);
    }
    dsa_reset(sa);
  }

  dsa_free(sa);

  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_dsa);
  mu_run_test(test_string_dup);
  mu_run_test(test_split);

  return NULL;
}

RUN_TESTS(all_tests)
