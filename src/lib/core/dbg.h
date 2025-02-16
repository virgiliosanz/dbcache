#pragma once
/**
 * Debug and error handling macros. Have ea look at test_dbg.h
 *
 * @see http://www.learncodethehardway.com/
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

char *timestamp(void);

#ifndef __FILENAME__
#ifdef __FILE_NAME__
#define __FILENAME__ __FILE_NAME__
#elif
#define __FILENAME__ __FILE__
#endif
#endif

#ifdef NDEBUG
#define debug(...)
#else
#define debug(...)                                                             \
    fprintf(stderr,                                                            \
            "%s DEBUG [%s:%d] (%s) - ",                                        \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            __func__);                                                         \
    fprintf(stderr, __VA_ARGS__);                                              \
    fprintf(stderr, "\n");
#endif

#define clean_errno() (errno == 0 ? "" : strerror(errno))

#define log_err(...)                                                           \
    fprintf(stderr,                                                            \
            "%s ERROR [%s:%d] (%s) %s - ",                                     \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            __func__,                                                          \
            clean_errno());                                                    \
    fprintf(stderr, __VA_ARGS__);                                              \
    fprintf(stderr, "\n")

#define log_warn(...)                                                          \
    fprintf(stderr,                                                            \
            "%s WARN [%s:%d] (%s) %s - ",                                      \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            __func__,                                                          \
            clean_errno());                                                    \
    fprintf(stderr, __VA_ARGS__);                                              \
    fprintf(stderr, "\n")

#define log_info(...)                                                          \
    fprintf(stderr,                                                            \
            "%s INFO [%s:%d] (%s) - ",                                         \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            __func__);                                                         \
    fprintf(stderr, __VA_ARGS__);                                              \
    fprintf(stderr, "\n")

#define check(A, ...)                                                          \
    if (!(A)) {                                                                \
        log_err(__VA_ARGS__);                                                  \
        errno = 0;                                                             \
        goto error;                                                            \
    }

#define check_mem(A) check((A), "Out of memory.")
#define check_debug(A, ...)                                                    \
    if (!(A)) {                                                                \
        debug(__VA_ARGS__);                                                    \
        errno = 0;                                                             \
        goto error;                                                            \
    }

#define sentinel(...)                                                          \
    {                                                                          \
        log_err(__VA_ARGS__);                                                  \
        errno = 0;                                                             \
        goto error;                                                            \
    }
