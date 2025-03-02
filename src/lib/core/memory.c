#include <core/dbg.h>
#include <memory.h>
#include <stdlib.h>

void *memdup(const void *src, size_t sz)
{
        void *mem = malloc(sz);
        return mem ? memcpy(mem, src, sz) : NULL;
}

void *realloc_zero(void *ptr, size_t old_size, size_t new_size)
{
        void *ptr_new = ptr;

        error_if(new_size < old_size,
                 error,
                 "realloc_zero new_size (%zu) not bigger than old_size (%zu)",
                 new_size,
                 old_size);

        ptr_new = realloc(ptr, new_size);
        error_if(!ptr_new, error, "no memory for %zu bytes", new_size);

        size_t diff   = new_size - old_size;
        void  *pStart = ((char *)ptr_new) + old_size;
        memset(pStart, 0, diff);

        ptr = ptr_new;

error:
        return ptr_new;
}
