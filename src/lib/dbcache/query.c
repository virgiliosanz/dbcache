#include <string.h>

#include <jsmn.h>
#include <pg_query.h>
#include <vendor/xxhash/xxhash.h>

#include <core/dbg.h>
#include <core/memory.h>

#include <dbcache/query.h>

/* #define MAX_JSON_TOKENS 8192 */
#define MAX_JSON_TOKENS 16384
#define TABLES_INIT_SIZE (4)

#define QI_NULL_ERR "query_info is null"

static void hash_query(query_info_t *qi);
static bool fingerprint_query(query_info_t *qi);
static bool normalize_query(query_info_t *qi);
static void query_info_reset(query_info_t *qi);
static bool fill_type_and_tables(query_info_t *qi);

bool query_parse(query_info_t *qi, char *query)
{
        error_if(qi == NULL, error, QI_NULL_ERR);
        error_if(query == NULL, error, "query is empty");

        bool r;

        query_info_reset(qi);

        qi->query = sdscpy(qi->query, query);

        r = fill_type_and_tables(qi);
        error_if(r == false, error, "geeting tables from sql");

        if (QT_UNKNOWN == qi->type) {
                warn("Unknown query type: %s", query);
        } else if (QT_PROCEDURE == qi->type) {
                trace("Procedure: %s", query);
        } else {
                r = fingerprint_query(qi);
                error_if(r == false, error, "fingerprinting query");

                r = normalize_query(qi);
                error_if(r == false, error, "normalizing query");

                hash_query(qi);
        }

        return true;

error:
        return false;
}

query_info_t *query_info_alloc(void)
{
        query_info_t *qi =
            ALLOC_INIT(query_info_t,
                       {.type           = QT_UNKNOWN,
                        .query          = sdsempty(),
                        .normalized     = sdsempty(),
                        .key[0]         = 0,
                        .fingerprint[0] = 0,
                        .tables         = sds_array_alloc(TABLES_INIT_SIZE)});
        error_if(qi == NULL, error, "empty");
        error_if(qi->key == NULL, error, "empty");
        error_if(qi->normalized == NULL, error, "empty");
        error_if(qi->tables == NULL, error, "empty");

        return qi;

error:
        query_info_free(qi);
        return NULL;
}

query_info_t *query_info_copy(const query_info_t *qi)
{
        query_info_t *copy = query_info_alloc();
        error_if(copy == NULL, error, "no memory");

        copy->type       = qi->type;
        copy->query      = sdsnewlen(qi->query, sdslen(qi->query));
        copy->normalized = sdsnewlen(qi->normalized, sdslen(qi->normalized));
        strncpy(copy->key, qi->key, HASH_KEY_SIZE);
        strncpy(copy->fingerprint, qi->fingerprint, HASH_KEY_SIZE);
        copy->tables = sds_array_copy(qi->tables);

        return copy;

error:
        return NULL;
}

void query_info_free(query_info_t *qi)
{
        if (!qi) return;

        sdsfree(qi->query);
        sdsfree(qi->normalized);
        sds_array_free(qi->tables);
        ALLOC_FREE(qi);
}

/*************************************
 * helper functions
 */

static void query_info_reset(query_info_t *qi)
{
        error_if(qi == NULL, error, QI_NULL_ERR);

        qi->type = QT_UNKNOWN;
        sdsclear(qi->query);
        sdsclear(qi->normalized);
        qi->key[0]         = 0;
        qi->fingerprint[0] = 0;
        sds_array_reset(qi->tables);

error:
        return;
}

static void hash_query(query_info_t *qi)
{
        error_if(qi == NULL, error, QI_NULL_ERR);

        XXH64_hash_t hash = XXH3_64bits(qi->query, strlen(qi->query));
        snprintf(qi->key, HASH_KEY_SIZE + 1, "%016lX", hash);

error:
        return;
}

static bool fingerprint_query(query_info_t *qi)
{
        PgQueryFingerprintResult result = {0};
        error_if(qi == NULL, error, QI_NULL_ERR);

        result = pg_query_fingerprint(qi->query);

        error_if(result.error,
                 error,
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
        PgQueryNormalizeResult result = {0};
        error_if(qi == NULL, error, QI_NULL_ERR);

        result = pg_query_normalize(qi->query);
        error_if(result.error,
                 error,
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

static bool fill_type_and_tables(query_info_t *qi)
{
        jsmntok_t          t[MAX_JSON_TOKENS];
        jsmn_parser        parser     = {0};
        bool               found_stmt = false;
        PgQueryParseResult result     = {0};

        error_if(qi == NULL, error, QI_NULL_ERR);

        // trace("Parsing: %s", qi->query);

        result = pg_query_parse(qi->query);
        error_if(result.error,
                 error,
                 "error: %s at %d on %s",
                 result.error->message,
                 result.error->cursorpos,
                 qi->query);

        size_t len = strlen(result.parse_tree);

        jsmn_init(&parser);
        int n = jsmn_parse(&parser, result.parse_tree, len, NULL, 0);
        error_if(n > MAX_JSON_TOKENS,
                 error,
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
                        value = sdscpylen(
                            value, &result.parse_tree[curr_at.start], len);

                        if (JSMN_STRING == prev_at.type) {
                                len = prev_at.end - prev_at.start;
                                key =
                                    sdscpylen(key,
                                              &result.parse_tree[prev_at.start],
                                              len);
                                if (strncmp(key, "relname", 7) == 0) {
                                        len = curr_at.end - curr_at.start;
                                        sdscpylen(
                                            value,
                                            &result.parse_tree[curr_at.start],
                                            len);
                                        /* log_info("table: %s", value); */
                                        sdstolower(
                                            value); // store table name
                                                    // lowercase to easy future
                                                    // comparissons
                                        sds_array_add(qi->tables, value);
                                }
                        }

                        if (!found_stmt) {
                                if (strncmp(value, "SelectStmt", 10) == 0) {
                                        qi->type   = QT_SELECT;
                                        found_stmt = true;
                                } else if (strncmp(value, "InsertStmt", 10) ==
                                           0) {
                                        qi->type   = QT_INSERT;
                                        found_stmt = true;
                                } else if (strncmp(value, "UpdateStmt", 10) ==
                                           0) {
                                        qi->type   = QT_UPDATE;
                                        found_stmt = true;
                                } else if (strncmp(value, "DeleteStmt", 10) ==
                                           0) {
                                        qi->type   = QT_DELETE;
                                        found_stmt = true;
                                } else if (strncmp(value, "CreateStmt", 10) ==
                                           0) {
                                        qi->type   = QT_CREATE;
                                        found_stmt = true;
                                } else if (strncmp(value, "DropStmt", 8) == 0) {
                                        qi->type   = QT_DROP;
                                        found_stmt = true;
                                } else if (strncmp(value,
                                                   "AlterTableStmt",
                                                   14) == 0) {
                                        qi->type   = QT_ALTER;
                                        found_stmt = true;
                                } else if (strncmp(value, "CallStmt", 8) == 0) {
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
