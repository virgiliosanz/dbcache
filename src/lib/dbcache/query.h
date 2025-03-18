#pragma once

#include <core/sds.h>

#include <dbcache/query.h>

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

typedef struct query_info {
        query_type_e type;
        sds          query;
        sds          normalized;
        char         key[HASH_KEY_SIZE + 1];
        char         fingerprint[HASH_KEY_SIZE + 1];
        sds_array_s *tables;
} query_info_s;

query_info_s *query_info_alloc(void);
query_info_s *query_info_copy(const query_info_s *qi);
void          query_parse(query_info_s *qi, char *query);
void          query_info_free(query_info_s *qi);
