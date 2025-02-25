/**
 * @file dbg.c
 * @author Virgilio Sanz <virgilio.sanz@gmail.com>
 * @date Apr 2017
 * @brief This files contains implemention for dbg.h
 *
 */
#include <core/dbg.h>
#include <time.h>

static dbg_level_t __global_debug_level = dbg_level_trace;

static const char *__global_debug_level_to_s[] = {
    "ERROR", "WARN", "INFO", "TRACE", "DEBUG"};

void dbg_level_set(dbg_level_t level) { __global_debug_level = level; }

dbg_level_t dbg_level_get(void) { return __global_debug_level; }

bool dbg_level_is_visible(dbg_level_t level)
{
    return (__global_debug_level >= level);
}

const char *dbg_level_str(dbg_level_t level)
{
    return __global_debug_level_to_s[level];
}

const char *dbg_time(void)
{
    static time_t     t;
    static char       buffer[26];
    static struct tm *tm;

    time(&t);
    tm = localtime(&t);
    strftime(buffer, 26, "%Y-%m-%d %H:%M:%S", tm);

    return buffer;
}
