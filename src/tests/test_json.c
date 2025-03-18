#undef NDEBUG

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <jsmn.h>
#include <pg_query.h>
#include <sds.h>
#include <vendor/xxhash/xxhash.h>

#include <core/dbg.h>
#include <core/memory.h>
#include <core/minunit.h>

#include "config_tests.h"

#define MAX_TABLES 32
#define MAX_TABLE_NAME 255
#define MAX_TYPE 10
#define MAX_TOKENS 8192
#define HASH_SIZE 16

typedef enum QueryType {
        QI_UNKNOWN = 0,
        QI_SELECT,
        QI_INSERT,
        QI_UPDATE,
        QI_DELETE,
        QI_CREATE,
        QI_ALTER,
        QI_PROCEDURE,
} QueryType;

typedef struct QueryInfo {
        QueryType type;
        char      tables[MAX_TABLES][MAX_TABLE_NAME + 1];
        size_t    n;
        char      key[HASH_SIZE + 1];
        char      fingerprint[HASH_SIZE + 1];
} QueryInfo;

void qi_init(QueryInfo *qi)
{
        for (size_t i = 0; i < qi->n; i++) {
                qi->tables[i][0] = 0;
        }
        qi->n              = 0;
        qi->type           = QI_UNKNOWN;
        qi->key[0]         = 0;
        qi->fingerprint[0] = 0;
}

char *qi_type2string(QueryType type)
{
        char *s = "Unknown";
        switch (type) {
        case QI_UNKNOWN:
                s = "Unknown";
                break;
        case QI_SELECT:
                s = "Select";
                break;
        case QI_INSERT:
                s = "Insert";
                break;
        case QI_UPDATE:
                s = "Update";
                break;
        case QI_DELETE:
                s = "Delete";
                break;
        case QI_CREATE:
                s = "Create";
                break;
        case QI_ALTER:
                s = "Alter";
                break;
        case QI_PROCEDURE:
                s = "Procedure";
                break;
        }

        return s;
}

int qi_find_table(const QueryInfo *qi, const char *table)
{
        for (size_t i = 0; i < qi->n; i++) {
                if (0 == strcmp(qi->tables[i], table)) {
                        return i;
                }
        }

        return -1;
}

void qi_add(QueryInfo *qi, const char *table)
{
        warn_if(MAX_TABLES < qi->n,
                "To many tables! curr = %zu max = %d",
                qi->n,
                MAX_TABLES);

        strncpy(qi->tables[qi->n], table, MAX_TABLE_NAME);
        qi->tables[qi->n][MAX_TABLE_NAME] = 0;
        qi->n++;
}

void qi_add_unique(QueryInfo *qi, const char *table)
{
        if (-1 != qi_find_table(qi, table)) return;

        qi_add(qi, table);
}

sds get_json_info(const char *query)
{
        sds                json = 0;
        PgQueryParseResult result;
        result = pg_query_parse(query);
        mu_assert(!result.error,
                  "error: %s at %d",
                  result.error->message,
                  result.error->cursorpos);
        /* trace("%s", result.parse_tree); */

        json = sdsnew(result.parse_tree);

        pg_query_free_parse_result(result);

        return json;
}

void qi_fill_key(QueryInfo *qi, const char *query)
{
        XXH64_hash_t hash = XXH3_64bits(query, strlen(query));
        snprintf(qi->key, HASH_SIZE + 1, "%016lX", hash);
}

void qi_fill_fingerprint(QueryInfo *qi, const char *query)
{
        PgQueryFingerprintResult result = pg_query_fingerprint(query);
        if (result.error) {
                warn("Error getting finger print: %s at %d",
                     result.error->message,
                     result.error->cursorpos);
        } else {
                strncpy(qi->fingerprint, result.fingerprint_str, HASH_SIZE);
                qi->fingerprint[HASH_SIZE] = 0;
        }
        pg_query_free_fingerprint_result(result);
}

void qi_fill_info(QueryInfo *qi, const char *query)
{
        jsmntok_t   t[MAX_TOKENS];
        jsmn_parser parser;

        bool found_stmt = false;

        sds json = get_json_info(query);
        /* log_info("JSON:\n%s", json); */
        size_t len = strlen(json);

        jsmn_init(&parser);
        int n = jsmn_parse(&parser, json, len, NULL, 0);
        if (MAX_TOKENS < n) {
                warn("The query has more than %d tokens = %d", MAX_TOKENS, n);
                return;
        }

        /* jsmn_parser parser; */
        jsmn_init(&parser);
        jsmn_parse(&parser, json, len, t, n);

        jsmntok_t curr_at;
        jsmntok_t prev_at;
        char      value[MAX_TABLE_NAME];
        char      key[MAX_TABLE_NAME];
        for (int i = 1; i < n; i++) {
                curr_at = t[i];
                prev_at = t[i - 1];

                if (JSMN_STRING == curr_at.type) {
                        len = curr_at.end - curr_at.start;
                        if (len > MAX_TABLE_NAME) len = MAX_TABLE_NAME;
                        strncpy(value, &json[curr_at.start], len);
                        value[len] = 0;

                        if (JSMN_STRING == prev_at.type) {
                                len = prev_at.end - prev_at.start;
                                strncpy(key, &json[prev_at.start], len);
                                key[len] = 0;
                                if (strncmp(key, "relname", 7) == 0) {
                                        len = curr_at.end - curr_at.start;
                                        strncpy(
                                            value, &json[curr_at.start], len);
                                        value[len] = 0;
                                        /* log_info("table: %s", value); */
                                        qi_add_unique(qi, value);
                                }
                        }

                        if (!found_stmt) {
                                if (strncmp(value, "SelectStmt", 10) == 0) {
                                        qi->type   = QI_SELECT;
                                        found_stmt = true;
                                } else if (strncmp(value, "InsertStmt", 10) ==
                                           0) {
                                        qi->type   = QI_INSERT;
                                        found_stmt = true;
                                } else if (strncmp(value, "UpdateStmt", 10) ==
                                           0) {
                                        qi->type   = QI_UPDATE;
                                        found_stmt = true;
                                } else if (strncmp(value, "DeleteStmt", 10) ==
                                           0) {
                                        qi->type   = QI_DELETE;
                                        found_stmt = true;
                                } else if (strncmp(value, "CreateStmt", 10) ==
                                           0) {
                                        qi->type   = QI_CREATE;
                                        found_stmt = true;
                                } else if (strncmp(value,
                                                   "AlterTableStmt",
                                                   14) == 0) {
                                        qi->type   = QI_ALTER;
                                        found_stmt = true;
                                } else if (strncmp(value, "CallStmt", 14) ==
                                           0) {
                                        qi->type   = QI_PROCEDURE;
                                        found_stmt = true;
                                }
                        }
                }
        }

        sdsfree(json);
        return;
}

void parse_query(QueryInfo *qi, const char *query)
{
        qi_fill_key(qi, query);
        qi_fill_fingerprint(qi, query);
        qi_fill_info(qi, query);
}

char *test_json(void)
{
        test_queries_s *test_query = test_queries;
        QueryInfo       qi         = {.n = 0};

        while (test_query->query != 0) {
                parse_query(&qi, test_query->query);

                test_query++;
        }
        return 0;
}

char *test_tables(void)
{
        test_queries_s *test_query = test_queries;
        QueryInfo       qi         = {.n = 0};
        size_t          found;

        while (test_query->query != 0) {
                qi_init(&qi);
                parse_query(&qi, test_query->query);
                found = 0;
                info("Query: %s (%s) type: %d '%s', tables:",
                     qi.key,
                     qi.fingerprint,
                     qi.type,
                     qi_type2string(qi.type));

                for (size_t i = 0; i < qi.n; i++) {
                        info("\t %s", qi.tables[i]);
                        for (int j = 0; test_query->tables[j] != 0; j++) {
                                if (0 == strcmp(qi.tables[i],
                                                test_query->tables[j])) {
                                        found++;
                                        break;
                                }
                        }
                }
                mu_assert(
                    found == qi.n,
                    "number of tables found differ -> found %zu != qi.n %zu",
                    found,
                    qi.n);
                test_query++;
        }
        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_json);
        mu_run_test(test_tables);

        return NULL;
}

RUN_TESTS(all_tests)
