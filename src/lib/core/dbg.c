/**
 * @file dbg.c
 * @author Virgilio Sanz <virgilio.sanz@gmail.com>
 * @date Apr 2017
 * @brief This files contains implemention for dbg.h
 *
 */
#include <core/dbg.h>
#include <time.h>

const char *DBG_LEVEL_TO_S[] = {"ERROR", "WARN", "INFO", "TRACE", "DEBUG"};
dbg_level_s DBG_LEVEL        = dbg_level_info;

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
