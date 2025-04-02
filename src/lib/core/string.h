#pragma once

#include <stddef.h>

// added functionality to strings
char *string_lower(char *);
char *string_upper(char *);

/**
 *
 */
typedef struct dynamic_string_array dynamic_string_array_s;

dynamic_string_array_s *dsa_alloc(size_t init_len, size_t str_init_len);
void                    dsa_free(dynamic_string_array_s *sa);

/** Copies the string s to the stack */
dynamic_string_array_s *
dsa_push(dynamic_string_array_s *sa, const char *s, const size_t len);
/** moves the "pointer" == n to the beggining */
void        dsa_reset(dynamic_string_array_s *sa);
size_t      dsa_len(const dynamic_string_array_s *sa);
const char *dsa_string_get(const dynamic_string_array_s *sa, size_t i);
size_t      dsa_string_len(const dynamic_string_array_s *sa, size_t i);
void        dsa_lower_strings(dynamic_string_array_s *sa);

dynamic_string_array_s *dsa_dup(dynamic_string_array_s       *to,
                                const dynamic_string_array_s *from);

char *dsa_join(const dynamic_string_array_s *sa, const char *sep);
void  dsa_split(dynamic_string_array_s *sa, char *source, const char *sep);
