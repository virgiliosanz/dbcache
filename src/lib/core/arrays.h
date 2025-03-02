#pragma once

/**
 * Dynamic array structure, architected to reuse contents.
 * Use:
 *   write: use push to add content,
 *   read: use array_at or foreach
 *
 * If you write using array_at, you might get out of bounds. Only array_push
 * resize the array. You can free the entire content using array_free_complete
 * by pasing a function that frees "type" objects.
 *
 * The way to reutilize objects is reseting the array using array_reset
 */
#include <core/memory.h>

#define array_define(type)                                                     \
        struct {                                                               \
                size_t n, m, s;                                                \
                type  *a;                                                      \
        }
#define array_init(type, v, len)                                               \
        do {                                                                   \
                (v).n = 0, (v).m = 0, (v).a = 0;                               \
                (v).s = sizeof(type);                                          \
                (v).a = calloc(len, (v).s);                                    \
                (v).m = len;                                                   \
        } while (0)

#define array_free(v) free((v).a)
#define array_at(v, i) ((v).a[(i)])
#define array_size(v) ((v).n)
#define array_max(v) ((v).m)
#define array_reset(v) ((v).n = 0)

#define array_resize(type, v, size)                                            \
    (v).a = (type *)realloc_zero((v).a, (v).m*(v).s, size*(v).s)); ((v).m = (size)

#define array_copy(type, v1, v0)                                               \
        do {                                                                   \
                if ((v1).m < (v0).n) array_resize(type, v1, (v0).n);           \
                (v1).n = (v0).n;                                               \
                memcpy((v1).a, (v0).a, sizeof(type) * (v0).n);                 \
        } while (0)

#define array_push(v, x)                                                       \
        do {                                                                   \
                if ((v).n == (v).m) {                                          \
                        size_t _new_m_ = (v).m * 2;                            \
                        (v).a          = realloc_zero(                         \
                            (v).a, (v).m * (v).s, _new_m_ * (v).s);   \
                        error_if((v).a == NULL, error, "not enough memory");   \
                        (v).m = _new_m_;                                       \
                }                                                              \
                (v).a[(v).n++] = (x);                                          \
        } while (0)

#define array_free_all(v, free_func)                                           \
        do {                                                                   \
                for (size_t _i_ = 0; _i_ < (v).m; _i_++) {                     \
                        free_func((v).a[_i_]);                                 \
                        (v).a[_i_] = 0;                                        \
                }                                                              \
                free((v).a);                                                   \
        } while (0);
