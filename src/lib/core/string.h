#pragma once

#include <stddef.h>

typedef struct string_stack {
        char  **ss;
        size_t *l;
        size_t  n;
        size_t  m;
} string_stack_s;

string_stack_s *string_stack_alloc(size_t initial_size);
void            string_stack_free(string_stack_s *sa);

/** Copies the string s to the stack */
string_stack_s *string_stack_push(string_stack_s *sa, const char *s);

char *string_stack_join(string_stack_s *sa, const char *sep);

/** This functions uses strtok so it destroys source string.... */
void string_stack_split(string_stack_s *sa, char *source, const char *sep);

/** moves the "pointer" == n to the beggining */
#define string_stack_reset(sa) ((sa)->n = 0)

#define string_stack_len(sa) ((sa)->n)
#define string_stack_get(sa, i) ((sa)->ss[i])
#define string_stack_len_s(sa, i) ((sa->l[i]))

// Helper string functions or missing functions
