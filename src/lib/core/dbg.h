#pragma once
/**
 * @file dbg.h
 * @author Virgilio Sanz <virgilio.sanz@gmail.com>
 * @date Apr 2017
 * @brief Contains debug macros an rutines for your program.
 *
 * A part from debugging the module it's really usefull to manage error
 * checking. Maily using *_if functions. For example:
 *
 * @code
 * #include <stdlib.h>
 * #include <dbg.h>
 *
 * int main() {
 *
 * 	int* mem = calloc(10000, sizeof(int));
 * 	error_if(NULL == mem, error, "Alloc error: %s", strerror(errno));
 *
 * 	free(mem);
 * 	return EXIT_SUCCESS;
 *
 * error:
 *  if (mem) free(mem);
 * 	return EXIT_FAILED;
 * };
 * @endcode
 *
 *
 * @see http://www.learncodethehardway.com/
 */
#include <stdbool.h>
#include <stdio.h>

typedef enum dbg_level {
        dbg_level_error = 0,
        dbg_level_warn,
        dbg_level_info,
        dbg_level_trace,
        dbg_level_debug,
        dbg_level_all
} dbg_level_t;

extern const char *DBG_LEVEL_TO_S[];
extern dbg_level_t DBG_LEVEL;

/**
 * Sets debug level.. You might chaning everywhere in your code. For example,
 * you want to debug just one method
 */
#define dbg_level_set(level) DBG_LEVEL = (level)
#define dbg_level_get() DBG_LEVEL
#define dbg_level_is_visible(level) (level) <= DBG_LEVEL
const char *dbg_time(void);

// __FILENAME__ is defined in CMakelist.txt and passed to compiler
#ifndef __FILENAME__
#ifdef __FILE_NAME__
#define __FILENAME__ __FILE_NAME__
#elif
#define __FILENAME__ __FILE__
#endif
#endif

/**
 * Generic Macro. Do not use it directly...
 */
#define print_log(level, ...)                                                  \
        if (dbg_level_is_visible(level)) {                                     \
                fprintf(stderr,                                                \
                        "[%s] %s - [%s:%d] (%s): ",                            \
                        DBG_LEVEL_TO_S[level],                                 \
                        dbg_time(),                                            \
                        __FILENAME__,                                          \
                        __LINE__,                                              \
                        __func__);                                             \
                fprintf(stderr, __VA_ARGS__);                                  \
                fprintf(stderr, "\n");                                         \
        }

/**
 * Info debug level. Use it for information on running, like normal activity
 * information
 */

#define error(...) print_log(dbg_level_error, __VA_ARGS__)
#define error_if(A, label, ...)                                                \
        if (A) {                                                               \
                error("assert failed: " #A " - " __VA_ARGS__);                 \
                goto label;                                                    \
        }

#define warn(...) print_log(dbg_level_warn, __VA_ARGS__)
#define warn_if(A, ...)                                                        \
        if (A) {                                                               \
                warn("assert failed: " #A " - " __VA_ARGS__);                  \
        }
/** alias for info */
#define info(...) print_log(dbg_level_info, __VA_ARGS__)
#define info_if(A, ...)                                                        \
        if (A) {                                                               \
                info("assert failed: " #A " - " __VA_ARGS__);                  \
        }

#define trace(...) print_log(dbg_level_trace, __VA_ARGS__)
#define trace_if(A, ...)                                                       \
        if (A) {                                                               \
                trace("assert failed: " #A " - " __VA_ARGS__);                 \
        }

#define debug(...) print_log(dbg_level_debug, __VA_ARGS__)
#define debug_if(A, ...)                                                       \
        if (A) {                                                               \
                debug("assert failed: " #A " - " __VA_ARGS__);                 \
        }

#define debug_hexdump(buffer, n, width)                                        \
        if (dbg_level_is_visible(dbg_level_debug)) {                           \
                print_log(dbg_level_info, "\n");                               \
                hexdump(stderr, buffer, n, width);                             \
        }
