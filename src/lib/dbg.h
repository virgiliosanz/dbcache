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
 *
 * - trace methods will only work if compiling in debug mode
 * - debug methods will only work if DEBUG_HERE is defined in the file
 *         use it only at .c level!!
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "hexdump.h"

// __FILENAME__ is defined in CMakelist.txt and passed to compiler
#ifndef __FILENAME__
#ifdef __FILE_NAME__
#define __FILENAME__ __FILE_NAME__
#elif
#define __FILENAME__ __FILE__
#endif
#endif

#define clean_errno() (errno == 0 ? "None" : strerror(errno))

/**
 * Generic Macro. Do not use it directly...
 */
#define print_log(level, ...)                                            \
        fprintf(stderr, "[%-5s] - [%s %d] %s(): ", #level, __FILENAME__, \
                __LINE__, __func__);                                     \
        fprintf(stderr, __VA_ARGS__);                                    \
        fprintf(stderr, "\n");

#define print_error(level, ...)                                        \
        fprintf(stderr, "[%-5s] - [%s %d] %s() errstr='%s': ", #level, \
                __FILENAME__, __LINE__, __func__, clean_errno());      \
        fprintf(stderr, __VA_ARGS__);                                  \
        fprintf(stderr, "\n");

/**
 * Info debug level. Use it for information on running, like normal activity
 * information
 */

#define error(...) print_error(ERROR, __VA_ARGS__)
#define error_if(A, label, ...)              \
        if (A) {                             \
                error(#A " - " __VA_ARGS__); \
                goto label;                  \
        }

#define warn(...) print_error(WARN, __VA_ARGS__)
#define warn_if(A, ...)                     \
        if (A) {                            \
                warn(#A " - " __VA_ARGS__); \
        }

#define info(...) print_log(INFO, __VA_ARGS__)
#define info_if(A, ...)                     \
        if (A) {                            \
                info(#A " - " __VA_ARGS__); \
        }

#ifdef NDEBUG
#define trace(...)
#define trace_if(...)
#else
#define trace(...) print_log(TRACE, __VA_ARGS__)
#define trace_if(A, ...)                     \
        if (A) {                             \
                trace(#A " - " __VA_ARGS__); \
        }
#endif

#ifndef DEBUG_HERE
#define debug(...)
#define debug_if(...)
#define debug_hexdump(buffer, n, width)
#else
#define debug(...) print_log(DEBUG, __VA_ARGS__)
#define debug_if(A, ...)                     \
        if (A) {                             \
                debug(#A " - " __VA_ARGS__); \
        }
#define debug_hexdump(buffer, n, width) \
        print_log(DEBUG, "\n");         \
        hexdump(stderr, buffer, n, width);
#endif
