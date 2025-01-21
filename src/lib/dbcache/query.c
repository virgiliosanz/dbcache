#include "sds.h"
#include <core/dbg.h>
#include <core/memory.h>
#include <dbcache/query.h>
#include <jsmn.h>
#include <pg_query.h>
#include <vendor/xxhash/xxhash.h>

/* #define MAX_JSON_TOKENS 8192 */
#define MAX_JSON_TOKENS 16384

static void hash_query(query_info_t *qi);
static bool fingerprint_query(query_info_t *qi);
static bool normalize_query(query_info_t *qi);
static void query_info_reset(query_info_t *qi);
static bool fill_type_and_tables(query_info_t *qi);

static void add_table(query_info_t *qi, sds table);

bool query_parse(query_info_t *qi, char *query)
{
    check(qi, "struct query info is empty");
    check(query, "query is empty");

    bool r;

    query_info_reset(qi);

    qi->query = sdscpy(qi->query, query);

    r = fill_type_and_tables(qi);
    check(r, "Error geeting tables");

    if (QT_UNKNOWN == qi->type) {
        log_info("Unknown query type: %s", query);
    } else if (QT_PROCEDURE == qi->type) {
        debug("Procedure: %s", query);
    } else {
        r = fingerprint_query(qi);
        check(r, "Error fingerpring query");

        r = normalize_query(qi);
        check(r, "Error normalizing query");

        hash_query(qi);
    }

    return true;

error:
    return false;
}

void query_info_init(query_info_t *qi)
{
    qi->type  = QT_UNKNOWN;
    qi->query = sdsnew("query");
    /* qi->normalized     = sdsempty(); */
    qi->normalized     = sdsnew("normalized");
    qi->key[0]         = 0;
    qi->fingerprint[0] = 0;
    qi->n_tables       = 0;
    for (int i = 0; i < MAX_TABLES; i++) {
        qi->tables[i] = sdsnew("table");
    }
}

void query_info_free(query_info_t *qi)
{
    sdsfree(qi->query);
    sdsfree(qi->normalized);
    for (int i = 0; i < MAX_TABLES; i++) {
        sdsfree(qi->tables[i]);
    }
}

/*************************************
 * helper functions
 */

static void query_info_reset(query_info_t *qi)
{
    qi->type = QT_UNKNOWN;
    sdsclear(qi->query);
    sdsclear(qi->normalized);
    qi->key[0]         = 0;
    qi->fingerprint[0] = 0;
    for (int i = 0; i < qi->n_tables; i++) {
        sdsclear(qi->tables[i]);
    }
    qi->n_tables = 0;
}

static void hash_query(query_info_t *qi)
{
    check(qi, "query is empty");

    XXH64_hash_t hash = XXH3_64bits(qi->query, strlen(qi->query));
    snprintf(qi->key, HASH_KEY_SIZE + 1, "%016lX", hash);

error:
    return;
}

static bool fingerprint_query(query_info_t *qi)
{
    PgQueryFingerprintResult result;

    result = pg_query_fingerprint(qi->query);
    check(!result.error,
          "Error getting fingerprint: %s at %d on: %s",
          result.error->message,
          result.error->cursorpos,
          qi->query);

    strncpy(qi->fingerprint, result.fingerprint_str, HASH_KEY_SIZE);
    qi->fingerprint[HASH_KEY_SIZE] = 0;
    pg_query_free_fingerprint_result(result);
    return true;

error:
    pg_query_free_fingerprint_result(result);
    return false;
}

static bool normalize_query(query_info_t *qi)
{
    PgQueryNormalizeResult result;
    result = pg_query_normalize(qi->query);
    check(!result.error,
          "error normalizing query: %s at %d on %s",
          result.error->message,
          result.error->cursorpos,
          qi->query);

    qi->normalized = sdscpy(qi->normalized, result.normalized_query);
    pg_query_free_normalize_result(result);
    return true;

error:
    pg_query_free_normalize_result(result);
    return false;
}

static void add_table(query_info_t *qi, sds table)
{
    int i;
    check(MAX_TABLES >= qi->n_tables,
          "To many tables! curr = %zu max = %d",
          qi->n_tables,
          MAX_TABLES);

    for (i = 0; i < qi->n_tables; i++) {
        if (0 == sdscmp(qi->tables[i], table)) break;
    }

    if (i != qi->n_tables) return; /* Table in list */

    qi->tables[qi->n_tables] =
        sdscpylen(qi->tables[qi->n_tables], table, sdslen(table));
    qi->n_tables++;

error:
    return;
}

static bool fill_type_and_tables(query_info_t *qi)
{

    jsmntok_t          t[MAX_JSON_TOKENS];
    jsmn_parser        parser;
    bool               found_stmt = false;
    PgQueryParseResult result;

    result = pg_query_parse(qi->query);
    check(!result.error,
          "error: %s at %d on %s",
          result.error->message,
          result.error->cursorpos,
          qi->query);

    size_t len = strlen(result.parse_tree);

    jsmn_init(&parser);
    int n = jsmn_parse(&parser, result.parse_tree, len, NULL, 0);
    check(MAX_JSON_TOKENS > n,
          "The query has more than %d tokens = %d",
          MAX_JSON_TOKENS,
          n);
    jsmn_init(&parser);
    jsmn_parse(&parser, result.parse_tree, len, t, n);

    jsmntok_t curr_at;
    jsmntok_t prev_at;
    sds       value = sdsnew("value");
    sds       key   = sdsnew("key");
    for (int i = 1; i < n; i++) {
        curr_at = t[i];
        prev_at = t[i - 1];

        if (JSMN_STRING == curr_at.type) {

            len   = curr_at.end - curr_at.start;
            value = sdscpylen(value, &result.parse_tree[curr_at.start], len);

            if (JSMN_STRING == prev_at.type) {
                len = prev_at.end - prev_at.start;
                key = sdscpylen(key, &result.parse_tree[prev_at.start], len);
                if (strncmp(key, "relname", 7) == 0) {
                    len = curr_at.end - curr_at.start;
                    sdscpylen(value, &result.parse_tree[curr_at.start], len);
                    /* log_info("table: %s", value); */
                    add_table(qi, value);
                }
            }

            if (!found_stmt) {
                if (strncmp(value, "SelectStmt", 10) == 0) {
                    qi->type   = QT_SELECT;
                    found_stmt = true;
                } else if (strncmp(value, "InsertStmt", 10) == 0) {
                    qi->type   = QT_INSERT;
                    found_stmt = true;
                } else if (strncmp(value, "UpdateStmt", 10) == 0) {
                    qi->type   = QT_UPDATE;
                    found_stmt = true;
                } else if (strncmp(value, "DeleteStmt", 10) == 0) {
                    qi->type   = QT_DELETE;
                    found_stmt = true;
                } else if (strncmp(value, "CreateStmt", 10) == 0) {
                    qi->type   = QT_CREATE;
                    found_stmt = true;
                } else if (strncmp(value, "AlterTableStmt", 14) == 0) {
                    qi->type   = QT_ALTER;
                    found_stmt = true;
                } else if (strncmp(value, "CallStmt", 14) == 0) {
                    qi->type   = QT_PROCEDURE;
                    found_stmt = true;
                }
            }
        }
    }

    pg_query_free_parse_result(result);

    return true;

error:

    pg_query_free_parse_result(result);
    return false;
}
