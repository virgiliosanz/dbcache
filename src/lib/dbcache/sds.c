#include <core/dbg.h>
#include <core/memory.h>
#include <dbcache/sds.h>
#include <stdlib.h>
#include <string.h>

sds_array_t *sds_array_alloc(size_t initial_size)
{
    sds_array_t *sa = ALLOC_INIT(
        sds_array_t, {.capacity = initial_size, .len = 0, .strings = 0});
    check_mem(sa);

    sa->strings = calloc(initial_size, sizeof(sds));
    check_mem(sa->strings);

    for (size_t i = 0; i < sa->capacity; i++)
        sa->strings[i] = sdsempty();

    return sa;

error:
    sds_array_free(sa);
    return NULL;
}

void sds_array_free(sds_array_t *sa)
{
    if (!sa) return;
    if (sa->strings) {
        for (size_t i = 0; i < sa->capacity; i++)
            sdsfree(sa->strings[i]);
    }
    ALLOC_FREE(sa);
}

sds_array_t *sds_array_add(sds_array_t *sa, sds s)
{
    if (sa->len == sa->capacity) {
        size_t new_capacity = sa->capacity * 2;
        sa->strings         = realloc(sa->strings, new_capacity * sizeof(sds));
        check_mem(sa->strings);
        for (size_t i = sa->capacity; i < new_capacity; i++) {
            sa->strings[i] = sdsempty();
            check_mem(sa->strings[i]);
        }
        sa->capacity = new_capacity;
    }
    sa->strings[sa->len] = sdscpylen(sa->strings[sa->len], s, sdslen(s));
    sa->len++;

    return sa;

error:
    return NULL;
}
