#pragma once

#include <dbcache/generics.h>

#include <core/string.h>
#include <dbcache/config.h>

// TODO: Add db_ type: database_type_e
typedef struct query {
        query_type_e type;

        char  *query;
        size_t query_len;
        char  *normalized;
        size_t normalized_len;
        char   key[HASH_KEY_SIZE + 1];
        char   fingerprint[HASH_KEY_SIZE + 1];
        bool   is_db_internal;

        dynamic_string_array_s *tables;
} query_s;

void     query_parse(query_s *qi, const char *query, const char *params);
query_s *query_alloc(void);
void     query_dup(query_s *to, const query_s *from);
query_s *query_copy(const query_s *qi);
void     query_free(query_s *qi);
/**
 * Look fo sql staments in network buffer
 * it looks for: select, insert, update, delete, create, alter and drop
 * returns position on buffer or -1 if nothing found.
 */
int query_find_sql(const char *buff, size_t len);
