#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct db    db_s;
typedef struct query query_s;

bool debug_alloc(db_s *db);
void debug_free(db_s *db);
void debug_client_req(db_s *db, const char *buff, const size_t n);
void debug_server_req(db_s *db, const char *buff, const size_t n);
bool debug_is_cacheable(db_s *db, const query_s *qi);
