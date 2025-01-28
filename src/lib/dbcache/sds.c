#include <core/dbg.h>
#include <core/memory.h>
#include <dbcache/sds.h>
#include <stdlib.h>
#include <string.h>

sds_array_t *sds_array_alloc(size_t initial_size)
{
    sds_array_t *sa = ALLOC_INIT(
        sds_array_t, {.capacity = initial_size, .len = 0, .strs = 0});
    check_mem(sa);

    sa->strs = calloc(initial_size, sizeof(sds));
    check_mem(sa->strs);

    return sa;

error:
    sds_array_free(sa);
    return NULL;
}

void sds_array_free(sds_array_t *sa)
{
    if (!sa) return;
    if (sa->strs) {
        for (size_t i = 0; i < sa->capacity; i++)
            sdsfree(sa->strs[i]);
    }
    ALLOC_FREE(sa->strs);
    ALLOC_FREE(sa);
}

#define sds_check_realloc(sa)                                                  \
    if (sa->len == sa->capacity) {                                             \
        size_t new_capacity = 0;                                               \
        new_capacity        = sa->capacity * 2;                                \
        sa->strs            = realloc(sa->strs, new_capacity * sizeof(sds));   \
        check_mem(sa->strs);                                                   \
        sa->capacity = new_capacity;                                           \
    }

sds_array_t *sds_array_add(sds_array_t *sa, sds s)
{

    sds_check_realloc(sa);

    if (sa->strs[sa->len]) {
        sa->strs[sa->len] = sdscpylen(sa->strs[sa->len], s, sdslen(s));
    } else {
        sa->strs[sa->len] = sdsdup(s);
    }
    sa->len++;

    return sa;

error:
    return NULL;
}

sds_array_t *sds_array_add_s(sds_array_t *sa, const char *s, size_t len)
{

    sds_check_realloc(sa);

    if (sa->strs[sa->len]) {
        sa->strs[sa->len] = sdscpylen(sa->strs[sa->len], s, len);
    } else {
        sa->strs[sa->len] = sdsnewlen(s, len);
    }
    sa->len++;

    return sa;

error:
    return NULL;
}
