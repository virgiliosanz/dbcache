#pragma once

// 16Kb
#define REDIS_CMD_MAX_SIZE_NUSAR (16384)

#define REDIS_RUNCHECK_NOUSAR(buffer, r, redis, cmd, ...)                      \
        sprintf(buffer, cmd, __VA_ARGS__);                                     \
        debug("[REDIS] %s", buffer);                                           \
        r = redisCommand(redis, buffer);                                       \
        error_if(NULL == r || REDIS_REPLY_ERROR == r->type, error, "'%s': %s", \
                 buffer, redis->errstr)

#define REDIS_ASYNC_RUNCHECK_NOUSAR(buffer, redis, callback, callback_data, \
                                    cmd, ...)                               \
        sprintf(buffer, cmd, __VA_ARGS__);                                  \
        debug("[REDIS ASYNC] '%s'", buffer);                                \
        redisAsyncCommand(redis, callback, callback_data, buffer);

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
//
// timing keys
// dbc:pgsql:{fingerprint:cbb3e4deacf17640}:time:127.0.0.1
// "labels":
// "db" "dbc:pgsql"
// "type" "timing"
// "hit_or_miss" "miss"
// "fingerprint" "cbb3e4deacf17640"
// "sql" "insert"
// "ip" "127.0.0.1"
//
// hit keys
// dbc:pgsql:{fingerprint:713f72b7d64d38f5}:hit:127.0.0.1
// "labels":
// "db" "dbc:pgsql"
// "type" "request"
// "hit_or_miss" "hit"
// "fingerprint" "713f72b7d64d38f5"
// "sql" "select"
// "ip" "127.0.0.1"
//
// miss keys
// dbc:pgsql:{fingerprint:badca1dce5dbd561}:miss:127.0.0.1
// "labels"
// "db" "dbc:pgsql"
// "type" "request"
// "hit_or_miss" "miss"
// "fingerprint" "badca1dce5dbd561"
// "sql" "select"
// "ip" "127.0.0.1"
//
// cached keys:
// dbc:pgsql:{fingerprint:095b5b2f10831434}:cached
// "labels"
// "db" "dbc:pgsql"
// "type" "cache"
// "action" "cached"
// "fingerprint" "095b5b2f10831434"
//
// cleanned keys
// dbc:pgsql:{fingerprint:441fb33a6d6a8c87}:cleaned
// "labels"
// "db" "dbc:pgsql"
// "type" "cache"
// "action" "clean"
// "fingerprint" "441fb33a6d6a8c87"

#define KEY_LIVE_FINGERPRINT(buff, key_fingerprint, hit_or_miss, ip_addr) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:%s:%s", key_fingerprint,  \
                        hit_or_miss, ip_addr)

// TS: queries cleaned for fingerprint
#define KEY_FINGERPRINT_QUERIES_CLEANED(buff, key_fingerprint, fired_by)      \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:cleaned:%s", key_fingerprint, \
                        fired_by)

// TS: queries cached for fingerprint
#define KEY_FINGERPRINT_QUERIES_CACHED(buff, key_fingerprint) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:cached", key_fingerprint)

// TS: time taken for query in fingerprint
#define KEY_LIVE_TIME_FINGERPRINT(buff, key_fingerprint, ip_addr)          \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:time:%s", key_fingerprint, \
                        ip_addr)

// STRING: live connections counter
#define KEY_CONNECTIONS_COUNTER(buff, prefix) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:metrics:connections", prefix)

// SET: List of connected IPs
#define KEY_CONNECTION_IPS(buff, prefix) \
        snprintf_nowarn(buff, KEY_MAX_SIZE, "%s:metrics:IPs", prefix)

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
