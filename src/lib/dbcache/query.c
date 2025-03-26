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

const char *QUERY_TYPE_TO_STRING[] = {"unknown",
                                      "select",
                                      "insert",
                                      "update",
                                      "delete",
                                      "create",
                                      "alter",
                                      "drop",
                                      "procedure"};

#define QI_NULL_ERR "query_info is null"

static void hash_query(query_info_s *qi);
static void fingerprint_query(query_info_s *qi);
static void normalize_query(query_info_s *qi);
static void query_info_reset(query_info_s *qi);
static void fill_type_and_tables(query_info_s *qi);

void query_parse(query_info_s *qi, const char *query)
{
        error_if(qi == NULL, error, QI_NULL_ERR);
        error_if(query == NULL, error, "query is empty");

        query_info_reset(qi);
        qi->query = sdscpy(qi->query, query);

        fill_type_and_tables(qi);
        fingerprint_query(qi);
        normalize_query(qi);
        hash_query(qi);

error:
        return;
}

query_info_s *query_info_alloc(void)
{
        query_info_s *qi =
            ALLOC_INIT(query_info_s,
                       {
                           .type           = QT_UNKNOWN,
                           .query          = sdsempty(),
                           .normalized     = sdsempty(),
                           .key[0]         = 0,
                           .fingerprint[0] = 0,
                           .tables         = sds_array_alloc(TABLES_INIT_SIZE),
                       });
        error_if(qi == NULL, error, "empty");
        error_if(qi->key == NULL, error, "empty");
        error_if(qi->normalized == NULL, error, "empty");
        error_if(qi->tables == NULL, error, "empty");

        return qi;

error:
        query_info_free(qi);
        return NULL;
}

query_info_s *query_info_copy(const query_info_s *qi)
{
        query_info_s *copy = query_info_alloc();
        error_if(copy == NULL, error, "no memory");

        copy->type       = qi->type;
        copy->query      = sdsnewlen(qi->query, sdslen(qi->query));
        copy->normalized = sdsnewlen(qi->normalized, sdslen(qi->normalized));
        copy->tables     = sds_array_copy(qi->tables);

        strncpy(copy->key, qi->key, HASH_KEY_SIZE);
        copy->key[HASH_KEY_SIZE] = 0;
        strncpy(copy->fingerprint, qi->fingerprint, HASH_KEY_SIZE);
        copy->fingerprint[HASH_KEY_SIZE] = 0;

        return copy;

error:
        return NULL;
}

void query_info_free(query_info_s *qi)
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

static void query_info_reset(query_info_s *qi)
{
        error_if(qi == NULL, error, QI_NULL_ERR);

        qi->type           = QT_UNKNOWN;
        qi->key[0]         = 0;
        qi->fingerprint[0] = 0;
        sdsclear(qi->query);
        sdsclear(qi->normalized);
        sds_array_reset(qi->tables);

error:
        return;
}

static void hash_query(query_info_s *qi)
{
        error_if(qi == NULL, error, QI_NULL_ERR);

        XXH64_hash_t hash = XXH3_64bits(qi->query, strlen(qi->query));
        snprintf(qi->key, HASH_KEY_SIZE + 1, "%016lX", hash);

error:
        return;
}

static void fingerprint_query(query_info_s *qi)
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

error:
        pg_query_free_fingerprint_result(result);
        return;
}

static void normalize_query(query_info_s *qi)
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

error:
        pg_query_free_normalize_result(result);
        return;
}

static void fill_type_and_tables(query_info_s *qi)
{
        jsmntok_t          t[MAX_JSON_TOKENS];
        jsmn_parser        parser     = {0};
        bool               found_stmt = false;
        PgQueryParseResult result     = {0};

        error_if(qi == NULL, error, QI_NULL_ERR);

        debug("Parsing: \n%s", qi->query);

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
        sds       val = sdsempty();
        sds       key = sdsempty();
        for (int i = 1; i < n; i++) {
                prev_at = t[i - 1];
                curr_at = t[i];
                len     = curr_at.end - curr_at.start;
                val = sdscpylen(val, &result.parse_tree[curr_at.start], len);
                len = prev_at.end - prev_at.start;
                key = sdscpylen(key, &result.parse_tree[prev_at.start], len);
                /* trace("prev: %s curr: %s", key, val); */

                if (JSMN_STRING == curr_at.type) {

                        if (JSMN_STRING == prev_at.type) {
                                // relname for every case, sval for drop table
                                len = curr_at.end - curr_at.start;
                                if (strncmp(key, "relname", 7) == 0) {
                                        sdscpylen(
                                            val,
                                            &result.parse_tree[curr_at.start],
                                            len);
                                        /* log_info("table: %s", value); */
                                        sdstolower(val); // store table name
                                                         // lowercase to easy
                                                         // future comparissons
                                        sds_array_add(qi->tables, val);
                                }
                                if (qi->type == QT_DROP &&
                                    strncmp(key, "sval", 4) == 0) {
                                        sdscpylen(
                                            val,
                                            &result.parse_tree[curr_at.start],
                                            len);
                                        /* log_info("table: %s", value); */
                                        sdstolower(val); // store table name
                                                         // lowercase to easy
                                                         // future comparissons
                                        sds_array_add(qi->tables, val);
                                }
                        }

                        if (!found_stmt) {
                                if (strncmp(val, "SelectStmt", 10) == 0) {
                                        qi->type   = QT_SELECT;
                                        found_stmt = true;
                                } else if (strncmp(val, "InsertStmt", 10) ==
                                           0) {
                                        qi->type   = QT_INSERT;
                                        found_stmt = true;
                                } else if (strncmp(val, "UpdateStmt", 10) ==
                                           0) {
                                        qi->type   = QT_UPDATE;
                                        found_stmt = true;
                                } else if (strncmp(val, "DeleteStmt", 10) ==
                                           0) {
                                        qi->type   = QT_DELETE;
                                        found_stmt = true;
                                } else if (strncmp(val, "CreateStmt", 10) ==
                                           0) {
                                        qi->type   = QT_CREATE;
                                        found_stmt = true;
                                } else if (strncmp(val, "DropStmt", 8) == 0) {
                                        qi->type   = QT_DROP;
                                        found_stmt = true;
                                } else if (strncmp(val, "AlterTableStmt", 14) ==
                                           0) {
                                        qi->type   = QT_ALTER;
                                        found_stmt = true;
                                } else if (strncmp(val, "CallStmt", 8) == 0) {
                                        qi->type   = QT_PROCEDURE;
                                        found_stmt = true;
                                }
                        }
                }
        }

error:

        pg_query_free_parse_result(result);
        return;
}
