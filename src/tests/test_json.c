#include "config_tests.h"
#include <core/memory.h>
#include <core/minunit.h>
#include <jsmn.h>
#include <pg_query.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TABLES (32)

typedef struct query_info {
    char  *type;
    char  *tables[MAX_TABLES];
    size_t n;
} query_info_t;

query_info_t *query_info_new(void)
{
    query_info_t *qi =
        ALLOC_INIT(query_info_t, {.type = 0, .tables = {0}, .n = 0});
    return qi;
}

void query_info_free(query_info_t *qi)
{
    for (int i = 0; i < qi->n; i++)
        free(qi->tables[i]);

    ALLOC_FREE(qi);
}

int query_info_exists(query_info_t *qi, const char *table)
{
    for (int i = 0; i < qi->n; i++) {
        if (0 == strcmp(qi->tables[i], table)) {
            return i;
        }
    }

    return -1;
}

void query_info_add(query_info_t *qi, const char *table)
{
    if (MAX_TABLES == qi->n) {
        log_warn("Cannot add more tables, max = %d", MAX_TABLES);
        return;
    }
    qi->tables[qi->n] = strdup(table);
    qi->n++;
}

void query_info_add_unique(query_info_t *qi, const char *table)
{
    if (-1 == query_info_exists(qi, table)) return;

    query_info_add(qi, table);
}

char *get_json_info(const char *query)
{
    char              *json = 0;
    PgQueryParseResult result;
    result = pg_query_parse(query);
    mu_assert(!result.error,
              "error: %s at %d",
              result.error->message,
              result.error->cursorpos);
    /* trace("%s", result.parse_tree); */

    json = strdup(result.parse_tree);
    pg_query_free_parse_result(result);

    return json;
}

query_info_t *parse_query(const char *query)
{
    query_info_t *qi = query_info_new();

    char *json = get_json_info(query);
    log_info("JSON:\n%s", json);

    jsmn_parser parser;
    jsmn_init(&parser);
    int n = jsmn_parse(&parser, json, strlen(json), NULL, 0);
    log_info("token number: %d", n);

    jsmntok_t *t = malloc(n * sizeof(jsmntok_t));
    check(t, "Error creating %d tokens", n);
    /* jsmntok_t t[8192]; */

    /* jsmn_parser parser; */
    jsmn_init(&parser);
    jsmn_parse(&parser, json, strlen(json), t, n);

    log_info("            TYPE       START   END  SIZE PAR");
    log_info("           ----------  -----  ----  ---- ---");
    jsmntok_t at;
    char     *type_str;
    char      name[128];
    for (int i = 0; i < n; i++) {
        at = t[i];
        switch (at.type) {
        case JSMN_UNDEFINED:
            type_str = "undefined";
            break;
        case JSMN_OBJECT:
            type_str = "object";
            break;
        case JSMN_ARRAY:
            type_str = "array";
            break;
        case JSMN_STRING:
            type_str = "string";
            strncpy(name, &json[at.start], at.end - at.start);
            name[at.end - at.start] = 0;
            log_info("Token %2d = %-10.10s (%4d - %4d, %3d) --> %s",
                     i,
                     type_str,
                     at.start,
                     at.end,
                     at.size,
                     name);
            break;
        case JSMN_PRIMITIVE:
            type_str = "primitive";
            break;
        }
    }

error:
    ALLOC_FREE(t);

    return qi;
}

char *test_json(void)
{
    test_queries_t *test_query = test_queries;

    while (test_query->query != 0) {
        query_info_t *qi = parse_query(test_query->query);

        query_info_free(qi);

        test_query++;
    }
    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    mu_run_test(test_json);

    return NULL;
}

RUN_TESTS(all_tests)
