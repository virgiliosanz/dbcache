#include <core/dbg.h>
#include <core/memory.h>
#include <core/string.h>
#include <ctype.h>
#include <string.h>

#define NOMEM "No memory"

typedef struct string {
  char *str;
  size_t n;
  size_t m;
} string_s;

typedef struct dynamic_string_array {
  string_s *strs;
  size_t str_len_init; // Initial len of a new string
  size_t n;            // number of strings already set
  size_t m;            // allocated strings number
} dynamic_string_array_s;

// ------------------ Helper Functions Definition -----------------------
static void dsa_init_strings(dynamic_string_array_s *sa, size_t from_pos);
static bool string_cpy(dynamic_string_array_s *sa, size_t i, const char *s,
                       size_t len);

// ------------------ DSA Interfaz implementation ------------------------

dynamic_string_array_s *dsa_alloc(size_t init_len, size_t str_len_init) {

  dynamic_string_array_s *sa = 0;
  error_if(init_len < 1, error, "initial size should be > 0: %zu", init_len);
  error_if(str_len_init < 1, error, "initial size should be > 0: %zu",
           str_len_init);

  sa = ALLOC_INIT(dynamic_string_array_s, {
                                              .str_len_init = str_len_init,
                                              .n = 0,
                                              .m = init_len,
                                          });
  error_if(!sa, error, NOMEM);

  sa->strs = calloc(init_len, sizeof(string_s));
  error_if(!sa->strs, error, NOMEM);

  dsa_init_strings(sa, 0);

  return sa;

error:
  dsa_free(sa);

  return sa;
}

void dsa_free(dynamic_string_array_s *sa) {
  if (!sa)
    return;

  if (sa->strs) {
    for (size_t i = 0; i < sa->m; i++) {
      ALLOC_FREE(sa->strs[i].str);
    }
    ALLOC_FREE(sa->strs);
  }
  ALLOC_FREE(sa);
}

dynamic_string_array_s *dsa_push(dynamic_string_array_s *sa, const char *s,
                                 size_t len) {
  error_if(!sa, error, "string stack empty");
  error_if(!s, error, "string to push is empty");

  if (sa->n == sa->m) {
    size_t new_len = sa->m * 2;
    debug("Make room in array for n: %zu to m: %zu", sa->n, new_len);

    sa->strs = realloc(sa->strs, new_len * sizeof(string_s));
    error_if(!sa->strs, error, NOMEM);

    sa->m = new_len;
    dsa_init_strings(sa, sa->n);
  }

  bool ok = false;

  ok = string_cpy(sa, sa->n, s, len);
  error_if(!ok, error, NOMEM);
  sa->n++;

error:
  return sa;
}

void dsa_reset(dynamic_string_array_s *sa) { sa->n = 0; }
size_t dsa_len(const dynamic_string_array_s *sa) { return sa->n; }
const char *dsa_string_get(const dynamic_string_array_s *sa, size_t i) {
  return sa->strs[i].str;
}
size_t dsa_string_len(const dynamic_string_array_s *sa, size_t i) {
  return sa->strs[i].n;
}

dynamic_string_array_s *dsa_dup(dynamic_string_array_s *to,
                                const dynamic_string_array_s *from) {
  error_if(!from, error, "string array to copy from is empty");

  if (!to) {
    debug("target string stack not initized. So, I do it!");
    to = dsa_alloc(from->n, from->str_len_init);
    error_if(!to, error, "No memory");
  }

  dsa_reset(to);
  for (size_t i = 0; i < from->n; i++) {
    dsa_push(to, from->strs[i].str, from->strs[i].n);
  }

error:
  return to;
}

char *dsa_join(const dynamic_string_array_s *sa, const char *sep) {
  char *s = 0;
  error_if(!sa, error, "string stack empty");
  error_if(!sep, error, "sep string empty");

  if (sa->n == 0)
    return s;

  // Calculate size of the string
  size_t sep_len = strlen(sep);
  size_t new_len = 1;
  new_len += (sa->n - 1) * sep_len;

  for (size_t i = 0; i < sa->n; i++) {
    new_len += sa->strs[i].n;
  }

  s = calloc(new_len, sizeof(char));
  error_if(!s, error, NOMEM);

  for (size_t i = 0, pos = 0; i < sa->n; i++) {
    memcpy(&s[pos], sa->strs[i].str, sa->strs[i].n);
    pos += sa->strs[i].n;
    // Add everytime but last
    if (i < (sa->n - 1)) {
      memcpy(&s[pos], sep, sep_len);
      pos += sep_len;
    }
  }
  /* s[new_len] = 0; */

error:
  return s;
}

void dsa_split(dynamic_string_array_s *sa, char *source, const char *sep) {
  size_t len = strlen(source);
  char s[len + 1];
  /* char *s = 0; */
  error_if(!sa, error, "string stack empty");
  error_if(!source, error, "source string empty");
  error_if(!sep, error, "sep string empty");

  dsa_reset(sa);

  /* s = calloc(len + 1, sizeof(char)); */
  error_if(NULL == s, error, "No memory");
  strcpy(s, source);

  char *token = strtok(s, sep);
  if (token == NULL)
    return;

  while (token != NULL) {
    dsa_push(sa, token, strlen(token));
    token = strtok(NULL, sep);
  }
  return;

error:
  return;
}

void dsa_lower_strings(dynamic_string_array_s *sa) {
  for (size_t i = 0; i < sa->n; i++) {
    string_lower(sa->strs[i].str);
  }
}

// Added functionality to strings
char *string_lower(char *s) {
  if (!s)
    return s;
  for (size_t i = 0; i < strlen(s); i++) {
    s[i] = tolower(s[i]);
  }
  return s;
}

char *string_upper(char *s) {
  if (!s)
    return s;
  for (size_t i = 0; i < strlen(s); i++) {
    s[i] = toupper(s[i]);
  }
  return s;
}

// -------------------------------------------------------------------
// HELPER Functions
// -------------------------------------------------------------------
static bool string_cpy(dynamic_string_array_s *sa, size_t i, const char *s,
                       size_t len) {

  if (sa->strs[i].m < len) {
    debug("Make room for stirng in pos: %zu from %zu to %zu", i, sa->strs[i].m,
          len);
    sa->strs[i].str = realloc(sa->strs[i].str, (len + 1) * sizeof(char));
    error_if(!sa->strs[i].str, error, NOMEM);
    sa->strs[i].m = len;
  }
  memcpy(sa->strs[i].str, s, len);
  sa->strs[i].str[len] = 0;
  sa->strs[i].n = len;

  return true;

error:
  return false;
}

static void dsa_init_strings(dynamic_string_array_s *sa, size_t from_pos) {

  debug("string array len: %zu max: %zu", sa->n, sa->m);
  debug("Initilize new strings to capacity len: %zu", sa->str_len_init);
  for (size_t i = from_pos; i < sa->m; i++) {
    sa->strs[i].str = calloc(sa->str_len_init + 1, sizeof(char));
    error_if(!sa->strs[i].str, error, "no memory");
    sa->strs[i].m = sa->str_len_init;
    sa->strs[i].n = 0;
  }

error:
  return;
}
