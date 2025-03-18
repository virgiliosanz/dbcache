#include <core/dbg.h>
#include <core/memory.h>
#include <core/sds.h>
#include <stdlib.h>
#include <string.h>

sds_array_s *sds_array_alloc(const size_t initial_size)
{
        sds_array_s *sa = ALLOC_INIT(
            sds_array_s, {.capacity = initial_size, .len = 0, .strs = 0});
        error_if(!sa, error, "no memory");

        sa->strs = calloc(initial_size, sizeof(sds));
        error_if(!sa->strs, error, "no memory");
        for (size_t i = 0; i < sa->capacity; i++) {
                sa->strs[i] = sdsempty();
        }

        return sa;

error:
        sds_array_free(sa);
        return NULL;
}

void sds_array_free(sds_array_s *sa)
{
        if (!sa) return;
        if (sa->strs) {
                for (size_t i = 0; i < sa->capacity; i++)
                        sdsfree(sa->strs[i]);
        }
        ALLOC_FREE(sa->strs);
        ALLOC_FREE(sa);
}

sds_array_s *sds_array_add(sds_array_s *sa, const sds s)
{
        return sds_array_add_s(sa, s, sdslen(s));
}

sds_array_s *sds_array_add_s(sds_array_s *sa, const char *s, const size_t len)
{
        if (sa->len == sa->capacity) {
                size_t new_capacity = sa->capacity * 2;

                sa->strs = realloc(sa->strs, new_capacity * sizeof(sds));
                error_if(!sa->strs, error, "no memory");

                for (size_t i = sa->capacity; i < new_capacity; i++) {
                        sa->strs[i] = sdsempty();
                }
                sa->capacity = new_capacity;
        }

        sa->strs[sa->len] = sdscpylen(sa->strs[sa->len], s, len);
        sa->len++;

        return sa;

error:
        return NULL;
}

sds sds_array_join(const sds_array_s *sa, const char *sep, const size_t n)
{
        return sdsjoinsds(sa->strs, n, sep, strlen(sep));
}

sds_array_s *sds_array_copy(const sds_array_s *sa)
{
        error_if(sa == NULL, error, "sds array is empty");
        sds_array_s *dest = sds_array_alloc(sds_array_len(sa));
        for (size_t i = 0; i < sds_array_len(sa); i++) {
                dest = sds_array_add(dest, sds_array_get(sa, i));
        }

        return dest;

error:
        return NULL;
}
