#pragma once

// ============================================================
// OBSERVABILITY KEYS MACROS
//

// TS: hit or miss for a fingerprint (query type) query
#define KEY_LIVE_FINGERPRINT(buff, key_fingerprint, hit_or_miss)               \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:%s", key_fingerprint, hit_or_miss)

// TS: time taken for query in fingerprint
#define KEY_LIVE_TIME_FINGERPRINT(buff, key_fingerprint)                       \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:time", key_fingerprint)

// TS: clean cache queries cleaned
#define KEY_LIVE_CLEAN_CACHE(buff, prefix)                                     \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:metrics}:clean", prefix)

// TS:new query added to cache
#define KEY_LIVE_ADD_CACHE(buff, prefix)                                       \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:metrics}:cached", prefix)

// Stream: new query added to cache
#define KEY_ADDED_QUERY_EV(buff, prefix)                                       \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:events}:new_query", prefix)

// Stream: Key for cache cleaned data: by fingerprint, by table
#define KEY_CACHE_DELETED_EV(buff, prefix)                                     \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:events}:cache_clean", prefix)

// ============================================================
// CACHE KEYS MACROS
//

// HASH: Query Key
#define KEY_QUERY(buff, prefix, query)                                         \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:queries:%s", prefix, query)

// HASH: finger print key, AKA query type list
#define KEY_FINGERPRINT(buff, prefix, fingerprint)                             \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:fingerprint:%s}", prefix, fingerprint)

// SET: list of queries for a query type list (fingerprint)
#define KEY_QUERIES_IN_FINGERPRINT(buff, key_fingerprint)                      \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:queries", key_fingerprint)

// SET: list of tables in fingerprint
#define KEY_TABLES_IN_FINGERPRINT(buff, key_fingerprint)                       \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "%s:tables", key_fingerprint)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TABLE(buff, prefix, table)                         \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:info}:table:%s", prefix, table)

// SET: list of query types per table
#define KEY_FINGERPRINTS_IN_TYPE(buff, prefix, qi_type)                        \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:info}:type:%s", prefix, qi_type)

// SET: List of tables
#define KEY_TABLES_LIST(buff, prefix)                                          \
        sdsclear(buff);                                                        \
        buff = sdscatprintf(buff, "{%s:info}:tables", prefix)
