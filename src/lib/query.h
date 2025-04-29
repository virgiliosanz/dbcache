#pragma once

#include <stdbool.h>
#include <stdlib.h>

#include "generics.h"

typedef struct dynamic_string_array dynamic_string_array_s;

typedef struct query {
        query_type_e type;

        char  *query;
        size_t query_len;
        char  *normalized;
        size_t normalized_len;
        char   key[HASH_KEY_SIZE + 1];
        char   fingerprint[HASH_KEY_SIZE + 1];

        bool parse_ok;

        dynamic_string_array_s *tables;
} query_s;

query_s *query_alloc(void);
void     query_free(query_s *qi);
void     query_parse(query_s *qi, const char *query, const char *params);
void     query_dup(query_s *to, const query_s *from);
query_s *query_copy(const query_s *qi);
void     query_reset(query_s *qi);
