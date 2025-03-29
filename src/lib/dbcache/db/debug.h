#pragma once
#include <dbcache/db.h>
#include <dbcache/query.h>

bool debug_alloc(db_s *dbp);
void debug_free(db_s *dbp);
void debug_client_req(db_s *dbp, const char *buff, const size_t n);
void debug_server_req(db_s *dbp, const char *buff, const size_t n);
bool debug_is_cacheable(db_s *dbp, const query_s *qi);
