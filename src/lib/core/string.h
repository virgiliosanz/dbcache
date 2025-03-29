#pragma once

#include <stddef.h>

typedef struct string_stack {
        char  **ss; // Array of strings
        size_t *l;  // Array of allocated sizes (not current string size)
        size_t  str_len_init; // Initial len of a new string
        size_t  n;            // number of strings already set
        size_t  m;            // allocated strings number
} string_stack_s;

string_stack_s *string_stack_alloc(size_t init_len, size_t str_init_len);
void            string_stack_free(string_stack_s *sa);

/** Copies the string s to the stack */
string_stack_s *string_stack_push(string_stack_s *sa, const char *s);

char *string_stack_join(string_stack_s *sa, const char *sep);

/** This functions uses strtok so it destroys source string.... */
void string_stack_split(string_stack_s *sa, char *source, const char *sep);

string_stack_s *string_stack_dup(string_stack_s       *to,
                                 const string_stack_s *from);

/** moves the "pointer" == n to the beggining */
#define string_stack_reset(sa) ((sa)->n = 0)

#define string_stack_len(sa) ((sa)->n)
#define string_stack_get(sa, i) ((sa)->ss[i])
#define string_stack_len_s(sa, i) ((sa->l[i]))

// added functionality to strings
char *string_lower(char *);
char *string_upper(char *);
