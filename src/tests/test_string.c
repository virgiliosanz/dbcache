#undef NDEBUG
#include <string.h>

#include <core/minunit.h>
#include <core/string.h>

static void string_stack_debug(const string_stack_s *sa) {
  for (size_t i = 0; i < string_stack_len(sa); i++) {
    debug("%zu: '%s'", i, string_stack_get(sa, i));
  }
  debug("sa in use: %zu capacity: %zu", sa->n, sa->m);
}

char *test_string_stack(void) {
  string_stack_s *sa;
  char s[1024];
  size_t n = 10;

  sa = string_stack_alloc(5, 10);
  mu_assert(sa, "Error initializing string_stack");

  trace("Prueba 1");
#define FMT "Hola: %zu"
  for (size_t i = 0; i < n; i++) {
    /* debug(FMT, i); */
    sprintf(s, FMT, i);
    sa = string_stack_push(sa, s);
  }
  mu_assert(string_stack_len(sa) == n, "len should be %zu", n);
  string_stack_debug(sa);

  for (size_t i = 0; i < n; i++) {
    sprintf(s, FMT, i);

    mu_assert(strcmp(s, string_stack_get(sa, i)) == 0, "'%s' != '%s'", s,
              string_stack_get(sa, i));
  }
  string_stack_reset(sa);
  mu_assert(string_stack_len(sa) == 0, "sa len should be zero");

#undef FMT
#define FMT "Hola ! Hola: %zu"

  trace("Prueba 2");
  n *= 2;
  for (size_t i = 0; i < n; i++) {
    /* debug(FMT, i); */
    sprintf(s, FMT, i);
    sa = string_stack_push(sa, s);
  }
  mu_assert(string_stack_len(sa) == n, "len should be %zu", n);
  string_stack_debug(sa);

  for (size_t i = 0; i < n; i++) {
    sprintf(s, FMT, i);

    mu_assert(strcmp(s, string_stack_get(sa, i)) == 0, "'%s' != '%s'", s,
              string_stack_get(sa, i));
  }
  string_stack_reset(sa);
  mu_assert(string_stack_len(sa) == 0, "sa len should be zero");

#undef FMT
#define FMT "Hola: %zu"
  trace("Prueba 3");
  n /= 4;
  for (size_t i = 0; i < n; i++) {
    /* debug(FMT, i); */
    sprintf(s, FMT, i);
    sa = string_stack_push(sa, s);
  }
  mu_assert(string_stack_len(sa) == n, "len should be %zu", n);
  string_stack_debug(sa);

  for (size_t i = 0; i < n; i++) {
    sprintf(s, FMT, i);

    mu_assert(strcmp(s, string_stack_get(sa, i)) == 0, "'%s' != '%s'", s,
              string_stack_get(sa, i));
  }

  char *ss = string_stack_join(sa, ", ");
  mu_assert(ss, "should not be NULL");
  debug("join: '%s'", ss);
  free(ss);

  string_stack_reset(sa);
  mu_assert(string_stack_len(sa) == 0, "sa len should be zero");
#undef FMT

  ss = string_stack_join(sa, ", ");
  mu_assert(ss == NULL, "should not be NULL");

  string_stack_free(sa);

  return 0;
}

char *test_string_dup(void) {
  string_stack_s *sa;
  char s[1024];
  size_t n = 10;

  sa = string_stack_alloc(5, 10);
  mu_assert(sa, "Error initializing string_stack");

  const char fmt[] = "This is just a test!!! but the number %zu";
  for (size_t i = 0; i < n; i++) {
    sprintf(s, fmt, i);
    string_stack_push(sa, s);
  }

  // string_stack_s *sa2 = string_stack_alloc(5, 10);
  string_stack_s *sa2 = 0;
  mu_assert(sa, "Error initializing string_stack");

  sa2 = string_stack_dup(sa2, sa);
  mu_assert(sa2, "Error duplicating string_stack");
  debug("Checking if the strings differ");
  for (size_t i = 0; i < string_stack_len(sa); i++) {
    debug("test %zu", i);
    mu_assert(strcmp(string_stack_get(sa, i), string_stack_get(sa2, i)) == 0,
              "strigns differ");
  }
  string_stack_free(sa);
  string_stack_free(sa2);

  return 0;
}

char *test_split(void) {

  char *tests[] = {"", "no_coma", "una coma, y otra",
                   "y, i, acaba, en, coma, 0, ", NULL};

  string_stack_s *sa = string_stack_alloc(10, 10);

  for (size_t j = 0; tests[j]; j++) {
    debug("-------------------------");
    debug("test with: '%s'", tests[j]);
    string_stack_split(sa, tests[j], ",");

    debug("strings found: ");
    for (size_t i = 0; i < string_stack_len(sa); i++) {
      debug("\t'%s'", string_stack_get(sa, i));
    }

    if (string_stack_len(sa) > 1) {
      char *s = string_stack_join(sa, ",");
      mu_assert(strcmp(s, tests[j]) == 0, "strings differ...");
      free(s);
    }
    string_stack_reset(sa);
  }

  string_stack_free(sa);

  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_string_stack);
  mu_run_test(test_string_dup);
  mu_run_test(test_split);

  return NULL;
}

RUN_TESTS(all_tests)
