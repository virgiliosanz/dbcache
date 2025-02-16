#pragma once
/**
 * @file memory.h
 * @author Virgilio Sanz <virgilio.sanz@gmail.com>
 * @date Apr 2017
 * @brief Useful macros for unit testing
 *
 *
 * @see http://www.learncthehardway.com
 */
#undef NDEBUG
#include <core/dbg.h>
#include <stdio.h>
#include <stdlib.h>

#define mu_suite_start() char *message = NULL

#define mu_assert(test, ...)                                                   \
    if (!(test)) {                                                             \
        log_err(__VA_ARGS__);                                                  \
        return #test;                                                          \
    }

#define mu_run_test(test)                                                      \
    printf("\n-----%s\n", " " #test);                                          \
    message = test();                                                          \
    tests_run++;                                                               \
    if (message) return message;

#define RUN_TESTS(name)                                                        \
    int main(void)                                                             \
    {                                                                          \
        printf("----\nRUNNING: \n");                                           \
        char *result = name();                                                 \
        if (result != 0) {                                                     \
            printf("FAILED: %s\n", result);                                    \
        } else {                                                               \
            printf("ALL TESTS PASSED\n");                                      \
        }                                                                      \
        printf("Tests run: %d\n", tests_run);                                  \
        exit(result != 0);                                                     \
    }

int tests_run;
