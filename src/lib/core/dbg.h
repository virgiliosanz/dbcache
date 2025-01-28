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
#define debug(M, ...)
#else
#define debug(M, ...)                                                          \
    fprintf(stderr,                                                            \
            "%s DEBUG [%s:%d] (%s) " M "\n",                                   \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            __func__,                                                          \
            ##__VA_ARGS__)
#endif

#define clean_errno() (errno == 0 ? "" : strerror(errno))
#define log_err(M, ...)                                                        \
    fprintf(stderr,                                                            \
            "%s ERROR [%s:%d] '%s': " M "\n",                                  \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            clean_errno(),                                                     \
            ##__VA_ARGS__)

#define log_warn(M, ...)                                                       \
    fprintf(stderr,                                                            \
            "%s WARN  [%s:%d] '%s': " M "\n",                                  \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            clean_errno(),                                                     \
            ##__VA_ARGS__)

#define log_info(M, ...)                                                       \
    fprintf(stderr,                                                            \
            "%s INFO  [%s:%d] " M "\n",                                        \
            timestamp(),                                                       \
            __FILENAME__,                                                      \
            __LINE__,                                                          \
            ##__VA_ARGS__)

#define check(A, M, ...)                                                       \
    if (!(A)) {                                                                \
        log_err(M, ##__VA_ARGS__);                                             \
        errno = 0;                                                             \
        goto error;                                                            \
    }

#define sentinel(M, ...)                                                       \
    {                                                                          \
        log_err(M, ##__VA_ARGS__);                                             \
        errno = 0;                                                             \
        goto error;                                                            \
    }

#define check_mem(A) check((A), "Out of memory.")
#define check_debug(A, M, ...)                                                 \
    if (!(A)) {                                                                \
        debug(M, ##__VA_ARGS__);                                               \
        errno = 0;                                                             \
        goto error;                                                            \
    }
