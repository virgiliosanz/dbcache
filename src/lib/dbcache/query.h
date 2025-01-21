#pragma once

#include <sds.h>
#include <stdbool.h>
#include <stddef.h>

#define MAX_TABLES 32
#define HASH_KEY_SIZE 16

typedef enum query_type {
    QT_UNKNOWN = 0,
    QT_SELECT,
    QT_INSERT,
    QT_UPDATE,
    QT_DELETE,
    QT_CREATE,
    QT_ALTER,
    QT_PROCEDURE,
} query_type_t;

typedef struct query_info {
    query_type_t type;
    sds          query;
    sds          normalized;
    char         key[HASH_KEY_SIZE + 1];
    char         fingerprint[HASH_KEY_SIZE + 1];
    size_t       n_tables;
    sds          tables[MAX_TABLES];
} query_info_t;

bool query_parse(query_info_t *qi, char *query);
void query_info_init(query_info_t *qi);
void query_info_free(query_info_t *qi);
