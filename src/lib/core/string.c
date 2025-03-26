#include <core/dbg.h>
#include <core/memory.h>
#include <core/string.h>
#include <string.h>

#define NOMEM "No memory"

string_stack_s *string_stack_alloc(size_t initial_size)
{
        string_stack_s *sa = 0;

        error_if(initial_size < 1,
                 error,
                 "initial size should be > 0: %zu",
                 initial_size);

        sa = ALLOC_INIT(string_stack_s,
                        {
                            .n = 0,
                            .m = initial_size,
                        });
        error_if(!sa, error, NOMEM);

        sa->ss = calloc(initial_size, sizeof(char *));
        error_if(!sa->ss, error, NOMEM);

        sa->l = calloc(initial_size, sizeof(size_t));
        error_if(!sa->l, error, NOMEM);

        return sa;

error:
        string_stack_free(sa);

        return sa;
}

void string_stack_free(string_stack_s *sa)
{
        if (!sa) return;

        if (sa->ss) {
                for (size_t i = 0; i < sa->m; i++) {
                        if (sa->ss[i]) {
                                free(sa->ss[i]);
                        }
                }
                free(sa->ss);
        }
        if (sa->l) free(sa->l);
        if (sa) free(sa);
        sa = 0;
}

string_stack_s *string_stack_push(string_stack_s *sa, const char *s)
{
        error_if(!sa, error, "string stack empty");

        if (!s) return sa;

        size_t size = 0;
        if (sa->n == sa->m) {
                size_t new_len = sa->m * 2;
                size           = new_len * sizeof(char *);
                sa->ss         = realloc(sa->ss, size);
                error_if(!sa->ss, error, NOMEM);

                size  = new_len * sizeof(size_t);
                sa->l = realloc(sa->l, size);
                error_if(!sa->l, error, NOMEM);

                sa->m = new_len;

                size = sizeof(char) * (strlen(s) + 1);
                for (size_t i = sa->n; i < sa->m; i++) {
                        sa->l[i]      = 0;
                        sa->ss[sa->n] = 0;
                }
        }

        size = strlen(s);

        if (sa->l[sa->n] < size) {
                if (sa->l[sa->n] > 0) {
                        sa->ss[sa->n] =
                            realloc(sa->ss[sa->n], (size + 1) * sizeof(char));
                        error_if(!sa->ss[sa->n], error, NOMEM);
                } else {
                        sa->ss[sa->n] = malloc((size + 1) * sizeof(char));
                        error_if(!sa->ss[sa->n], error, NOMEM);
                }
        }
        strncpy(sa->ss[sa->n], s, size);
        sa->ss[sa->n][size] = 0;
        sa->l[sa->n]        = size;
        sa->n++;

error:
        return sa;
}

char *string_stack_join(string_stack_s *sa, const char *sep)
{
        char *s = 0;
        error_if(!sa, error, "string stack empty");
        error_if(!sep, error, "sep string empty");

        if (sa->n == 0) return s;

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
                        strncat(s, sep, sep_len);
                }
        }
        s[new_len] = 0;

error:
        return s;
}

void string_stack_split(string_stack_s *sa, char *source, const char *sep)
{
        error_if(!sa, error, "string stack empty");
        error_if(!source, error, "source string empty");
        error_if(!sep, error, "sep string empty");

        char *s = strdup(source);

        string_stack_reset(sa);
        char *token = strtok(s, sep);
        if (token == NULL) return;

        while (token != NULL) {
                string_stack_push(sa, token);

                token = strtok(NULL, sep);
        }

        free(s);
error:
        return;
}
