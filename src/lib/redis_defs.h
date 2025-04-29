#pragma once

#define REDIS_RUNCHECK(r, redis, cmd, ...)                                  \
        debug("[REDIS] " #cmd, __VA_ARGS__);                                \
        r = redisCommand(redis, cmd, __VA_ARGS__);                          \
        warn_if(NULL == r || REDIS_REPLY_ERROR == r->type, "'" cmd "': %s", \
                __VA_ARGS__, redis->errstr)

#define REDIS_ASYNC_RUNCHECK(redis, callback, callback_data, cmd, ...) \
        debug("[REDIS ASYNC] " #cmd, __VA_ARGS__);                     \
        redisAsyncCommand(redis, callback, callback_data, cmd, __VA_ARGS__);

// ============================================================
// KEYS MACROS
//

// wrapper macro with compiler specific pragmas
// works for any gcc
// works from g++ 10.1
#ifndef __GNUC__
#define snprintf_nowarn snprintf
#else
#define snprintf_nowarn(...)                                               \
        __extension__({                                                    \
                _Pragma("GCC diagnostic push");                            \
                _Pragma("GCC diagnostic ignored \"-Wformat-truncation\""); \
                const int _snprintf_nowarn = snprintf(__VA_ARGS__);        \
                _Pragma("GCC diagnostic pop");                             \
                _snprintf_nowarn;                                          \
        })
#endif

// ============================================================
// GENERIC KEY MACROS
// ============================================================
// dbc:debug:{fingerprint:036e7d28afd57076}:queries:1A6E41069CB07AFB
// The size of :queres:xhash (xhash = 16 + :queries: = 9)
#define KEY_FINGERPRINT_FROM_QUERY_KEY(buff, key_query, key_query_len) \
        memcpy(buff, key_query, key_query_len - 25);                   \
        buff[key_query_len - 25] = 0

// dbc:debug:{fingerprint:036e7d28afd57076}
#define FINGERPRINT_FROM_KEY_FINGERPRINT(buff, key_fingerprint,       \
                                         key_fingerprint_len)         \
        memcpy(buff, &key_fingerprint[key_fingerprint_len - 17], 16); \
        buff[16] = 0

#define KEY_PREFIX_FROM_KEY_FINGERPRINT(buff, key_fingerprint,   \
                                        key_fingerprint_len)     \
        memcpy(buff, key_fingerprint, key_fingerprint_len - 31); \
        buff[key_fingerprint_len - 31] = 0;

// ============================================================
// MONITORIG KEY MACROS
// ============================================================

// TS: hit or miss for a fingerprint (query type) query
#define KEY_LIVE_FINGERPRINT(buff, key_fingerprint, hit_or_miss)      \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:%s", key_fingerprint, \
                        hit_or_miss)

// TS: queries cleaned for fingerprint
#define KEY_FINGERPRINT_QUERIES_CLEANED(buff, key_fingerprint) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:cleaned", key_fingerprint)

// TS: queries cached for fingerprint
#define KEY_FINGERPRINT_QUERIES_CACHED(buff, key_fingerprint) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:cached", key_fingerprint)

// TS: time taken for query in fingerprint
#define KEY_LIVE_TIME_FINGERPRINT(buff, key_fingerprint) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:time", key_fingerprint)

// STRING: live connections counter
#define KEY_CONNECTIONS_COUNTER(buff, prefix) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:metrics:connections", prefix)

// ============================================================
// CACHE KEY MACROS
// ============================================================

// HASH: finger print key, AKA query type list
#define KEY_FINGERPRINT(buff, prefix, fingerprint)                         \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:{fingerprint:%s}", prefix, \
                        fingerprint)

// HASH: Query Key
#define KEY_QUERY(buff, key_fingerprint, query)                               \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:queries:%s", key_fingerprint, \
                        query)

// SET: list of queries for a query type list (fingerprint)
#define KEY_QUERIES_IN_FINGERPRINT(buff, key_fingerprint) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:queries", key_fingerprint)

// SET: list of tables in fingerprint
#define KEY_TABLES_IN_FINGERPRINT(buff, key_fingerprint) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:tables", key_fingerprint)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TABLE(buff, prefix, table) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:info:table:%s", prefix, table)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TYPE(buff, prefix, qi_type) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:info:type:%s", prefix, qi_type)

// SET: List of tables
#define KEY_TABLES_LIST(buff, prefix) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:info:tables", prefix)
