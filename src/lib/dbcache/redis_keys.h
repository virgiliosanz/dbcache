#pragma once

// ============================================================
// KEYS MACROS
//

// wrapper macro with compiler specific pragmas
// works for any gcc
// works from g++ 10.1
#ifndef __GNUC__
#define snprintf_nowarn snprintf
#else
#define snprintf_nowarn(...)                                                   \
        __extension__({                                                        \
                _Pragma("GCC diagnostic push");                                \
                _Pragma("GCC diagnostic ignored \"-Wformat-truncation\"");     \
                const int _snprintf_nowarn = snprintf(__VA_ARGS__);            \
                _Pragma("GCC diagnostic pop");                                 \
                _snprintf_nowarn;                                              \
        })
#endif

// TS: hit or miss for a fingerprint (query type) query
#define KEY_LIVE_FINGERPRINT(buff, key_fingerprint, hit_or_miss)               \
        snprintf_nowarn(                                                       \
            buff, KEY_MAX_SIZE, "%s:%s", key_fingerprint, hit_or_miss)

// TS: time taken for query in fingerprint
#define KEY_LIVE_TIME_FINGERPRINT(buff, key_fingerprint)                       \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:time", key_fingerprint)

// TS:new query added to cache
#define KEY_LIVE_ADD_CACHE(buff, prefix)                                       \
        snprintf_nowarn(                                                       \
            buff, KEY_MAX_SIZE, "{%s:metrics}:queries_cached", prefix)

// Stream: new query added to cache
#define KEY_ADDED_QUERY_EV(buff, prefix)                                       \
        snprintf_nowarn(                                                       \
            buff, KEY_MAX_SIZE, "{%s:events}:queries_cached", prefix)

// TS: clean cache queries cleane
#define KEY_LIVE_CLEAN_CACHE(buff, prefix)                                     \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "{%s:metrics}:cache_cleans", prefix)

// Stream: Key for cache cleaned data: by fingerprint, by table
#define KEY_CACHE_DELETED_EV(buff, prefix)                                     \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "{%s:events}:cache_cleans", prefix)

// ============================================================
// CACHE KEYS MACROS
//

// HASH: Query Key
#define KEY_QUERY(buff, prefix, query)                                         \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:queries:%s", prefix, query)

// HASH: finger print key, AKA query type list
#define KEY_FINGERPRINT(buff, prefix, fingerprint)                             \
        snprintf_nowarn(                                                       \
            buff, KEY_MAX_SIZE, "{%s:fingerprint:%s}", prefix, fingerprint)

// SET: list of queries for a query type list (fingerprint)
#define KEY_QUERIES_IN_FINGERPRINT(buff, key_fingerprint)                      \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:queries", key_fingerprint)

// SET: list of tables in fingerprint
#define KEY_TABLES_IN_FINGERPRINT(buff, key_fingerprint)                       \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:tables", key_fingerprint)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TABLE(buff, prefix, table)                         \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "{%s:info}:table:%s", prefix, table)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TYPE(buff, prefix, qi_type)                        \
        snprintf_nowarn(                                                       \
            buff, KEY_MAX_SIZE, "{%s:info}:type:%s", prefix, qi_type)

// SET: List of tables
#define KEY_TABLES_LIST(buff, prefix)                                          \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "{%s:info}:tables", prefix)
