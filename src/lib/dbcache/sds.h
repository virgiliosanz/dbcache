#pragma once

#include <sds.h>

typedef struct sds_array {
    sds   *strings;
    size_t len;
    size_t capacity;
} sds_array_t;

sds_array_t *sds_array_alloc(size_t initial_size);
void         sds_array_free(sds_array_t *sa);
sds_array_t *sds_array_add(sds_array_t *sa, sds s);

#define sds_array_len(sa) (sa)->len
#define sds_array_reset(sa) (sa)->len = 0
#define sds_array_get(sa, i) (sa)->strings[i]
#define sds_array_foreach(sa) for (size_t __i; __i < (sa)->len; __i++)
