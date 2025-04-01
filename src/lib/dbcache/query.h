#pragma once

#include <core/string.h>

#define HASH_KEY_SIZE (16)

#define QUERY_TYPES_N (9)
typedef enum query_type {
        QT_UNKNOWN = 0,
        QT_SELECT,
        QT_INSERT,
        QT_UPDATE,
        QT_DELETE,
        QT_CREATE,
        QT_ALTER,
        QT_DROP,
        QT_PROCEDURE,
} query_type_e;

extern const char *QUERY_TYPE_TO_STRING[];

typedef struct query {
        query_type_e            type;
        char                   *query;
        size_t                  query_len;
        char                   *normalized;
        size_t                  normalized_len;
        char                    key[HASH_KEY_SIZE + 1];
        char                    fingerprint[HASH_KEY_SIZE + 1];
        dynamic_string_array_s *tables;
} query_s;

void     query_parse(query_s *qi, const char *query, const char *params);
query_s *query_alloc(void);
void     query_dup(query_s *to, const query_s *from);
query_s *query_copy(const query_s *qi);
void     query_free(query_s *qi);
