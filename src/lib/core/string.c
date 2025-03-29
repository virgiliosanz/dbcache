#include <core/dbg.h>
#include <core/memory.h>
#include <core/string.h>
#include <ctype.h>
#include <string.h>

#define NOMEM "No memory"

string_stack_s *string_stack_alloc(size_t init_len, size_t str_len_init) {
  string_stack_s *sa = 0;

  error_if(init_len < 1, error, "initial size should be > 0: %zu", init_len);
  error_if(str_len_init < 1, error, "initial size should be > 0: %zu",
           str_len_init);

  sa = ALLOC_INIT(string_stack_s, {
                                      .str_len_init = str_len_init,
                                      .n = 0,
                                      .m = init_len,
                                  });
  error_if(!sa, error, NOMEM);

  sa->ss = calloc(init_len, sizeof(char *));
  error_if(!sa->ss, error, NOMEM);

  sa->l = calloc(init_len, sizeof(size_t));
  error_if(!sa->l, error, NOMEM);

  for (size_t i = 0; i < init_len; i++) {
    sa->ss[i] = calloc(str_len_init + 1, sizeof(char));
    error_if(!sa->ss[i], error, "no memory");
    sa->l[i] = str_len_init;
  }

  return sa;

error:
  string_stack_free(sa);

  return sa;
}

void string_stack_free(string_stack_s *sa) {
  if (!sa)
    return;

  if (sa->ss) {
    for (size_t i = 0; i < sa->m; i++) {
      ALLOC_FREE(sa->ss[i]);
    }
    ALLOC_FREE(sa->ss);
  }
  ALLOC_FREE(sa->l);
  ALLOC_FREE(sa);
}

string_stack_s *string_stack_push(string_stack_s *sa, const char *s) {
  error_if(!sa, error, "string stack empty");

  if (!s)
    return sa;

  size_t size = 0;
  if (sa->n == sa->m) {
    debug("Reallocation stack n: %zu m: %zu", sa->n, sa->m);
    size_t new_len = sa->m * 2;
    size = new_len * sizeof(char *);
    sa->ss = realloc(sa->ss, size);
    error_if(!sa->ss, error, NOMEM);

    size = new_len * sizeof(size_t);
    sa->l = realloc(sa->l, size);
    error_if(!sa->l, error, NOMEM);

    sa->m = new_len;

    size = sizeof(char) * (strlen(s) + 1);
    for (size_t i = sa->n; i < sa->m; i++) {
      sa->ss[i] = calloc(sa->str_len_init + 1, sizeof(char));
      error_if(!sa->ss[i], error, "no memory");
      sa->l[i] = sa->str_len_init;
    }
  }

  size = strlen(s);
  if (sa->l[sa->n] < size) {
    debug("Reallocation string in pos: %zu from %zu to %zu", sa->n,
          sa->l[sa->n], size);
    sa->ss[sa->n] = realloc(sa->ss[sa->n], (size + 1) * sizeof(char));
    error_if(!sa->ss[sa->n], error, NOMEM);
    sa->l[sa->n] = size;
  }
  strcpy(sa->ss[sa->n], s);
  sa->ss[sa->n][size] = 0;
  sa->n++;

error:
  return sa;
}

char *string_stack_join(string_stack_s *sa, const char *sep) {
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
    new_len += sa->l[i];
  }

  s = calloc(new_len, sizeof(char));
  error_if(!s, error, NOMEM);

  for (size_t i = 0; i < sa->n; i++) {
    strncat(s, sa->ss[i], sa->l[i]);
    // Add everytime but last
    if (i < (sa->n - 1)) {
      strcat(s, sep);
    }
  }

error:
  return s;
}

void string_stack_split(string_stack_s *sa, char *source, const char *sep) {
  size_t len = strlen(source);
  char s[len + 1];
  /* char *s = 0; */
  error_if(!sa, error, "string stack empty");
  error_if(!source, error, "source string empty");
  error_if(!sep, error, "sep string empty");

  string_stack_reset(sa);

  /* s = calloc(len + 1, sizeof(char)); */
  error_if(NULL == s, error, "No memory");
  strcpy(s, source);

  char *token = strtok(s, sep);
  if (token == NULL)
    return;

  while (token != NULL) {
    string_stack_push(sa, token);
    token = strtok(NULL, sep);
  }
  /* free(s); */
  return;

error:
  /* if (s) free(s); */
  return;
}

string_stack_s *string_stack_dup(string_stack_s *to,
                                 const string_stack_s *from) {
  error_if(!from, error, "string stack is empty");

  if (!to) {
    debug("target string stack not initized. So, I do it!");
    to = string_stack_alloc(from->n, from->str_len_init);
    error_if(!to, error, "No memory");
  }

  string_stack_reset(to);
  for (size_t i = 0; i < from->n; i++) {
    string_stack_push(to, string_stack_get(from, i));
  }

error:
  return to;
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
