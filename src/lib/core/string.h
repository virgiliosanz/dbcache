#pragma once

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

// added functionality to strings
char *string_lower(char *);
char *string_upper(char *);

/**
 * Dinamic strings
 */
typedef struct dynamic_string dynamic_string_s;
dynamic_string_s             *ds_alloc(ssize_t initial_size);
dynamic_string_s             *ds_strcpy_alloc(const char *s);
dynamic_string_s             *ds_printf_alloc(const char *format, ...);

void    ds_free(dynamic_string_s *ds);
ssize_t ds_realloc(dynamic_string_s *ds, const ssize_t new_size);

// Moves the size to 0 and the string to empty. But does't release memory
void ds_reset(dynamic_string_s *ds);

// All of the following functions enlarge the size of the string if needed.
ssize_t ds_dup(dynamic_string_s *to, const dynamic_string_s *from);
ssize_t ds_strcat(dynamic_string_s *to, const char *from);
ssize_t ds_strncat(dynamic_string_s *to, const char *from, ssize_t len);
ssize_t ds_strcpy(dynamic_string_s *ds, const char *s);
ssize_t ds_strncpy(dynamic_string_s *ds, const char *s, ssize_t len);
ssize_t ds_printf(dynamic_string_s *ds, const char *format, ...);

// Some utilityfunctions
ssize_t     ds_cmp(const dynamic_string_s *l, const dynamic_string_s *r);
const char *ds_str(const dynamic_string_s *ds);
ssize_t     ds_len(const dynamic_string_s *ds);
ssize_t     ds_capacity(const dynamic_string_s *ds);

/**
 * dinamyc array of strings.
 */
typedef struct dynamic_string_array dynamic_string_array_s;

/** Alloc a new string array with an initial len number of strings of str_init_len size */
dynamic_string_array_s *dsa_alloc(ssize_t init_len, ssize_t str_init_len);
void                    dsa_free(dynamic_string_array_s *sa);

/** Copies the string s to the stack */
void dsa_push(dynamic_string_array_s *sa, const char *s, const ssize_t len);
void dsa_push_ds(dynamic_string_array_s *sa, const dynamic_string_s *s);
/** moves the "pointer" == n to the beggining */
void        dsa_reset(dynamic_string_array_s *sa);
ssize_t     dsa_len(const dynamic_string_array_s *sa);
const char *dsa_string_get(const dynamic_string_array_s *sa, ssize_t i);
ssize_t     dsa_string_len(const dynamic_string_array_s *sa, ssize_t i);
void        dsa_lower_strings(dynamic_string_array_s *sa);

void dsa_dup(dynamic_string_array_s *to, const dynamic_string_array_s *from);

char *dsa_join(const dynamic_string_array_s *sa, const char *sep);
void  dsa_split(dynamic_string_array_s *sa, char *source, const char *sep);
