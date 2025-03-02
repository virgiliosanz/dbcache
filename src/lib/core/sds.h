#pragma once

#include <sds.h>
#include <stdbool.h>

/**
 * The sds array is meant to maintain its own sds strings, so they can be
 * reutilized. I mean, it copies the content of the sds string pased to
 * sds_array_add and free all of them in sds_array_free
 */
typedef struct sds_array {
        sds   *strs;
        size_t len;
        size_t capacity;
} sds_array_t;

sds_array_t *sds_array_alloc(const size_t initial_size);
void         sds_array_free(sds_array_t *sa);

sds_array_t *sds_array_add(sds_array_t *sa, const sds s);
sds_array_t *sds_array_add_s(sds_array_t *sa, const char *s, const size_t len);
sds_array_t *sds_array_copy(const sds_array_t *sa);

sds sds_array_join(const sds_array_t *sa, const char *sep, const size_t n);

#define sds_array_len(sa) (sa)->len
#define sds_array_reset(sa) (sa)->len = 0
#define sds_array_get(sa, i) (sa)->strs[i]
