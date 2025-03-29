#pragma once
#include <dbcache/db.h>
#include <dbcache/query.h>

bool pgsql_alloc(db_s *dbp);
void pgsql_free(db_s *dbp);
void pgsql_client_req(db_s *dbp, const char *buff, const size_t n);
void pgsql_server_req(db_s *dbp, const char *buff, const size_t n);
bool pgsql_is_cacheable(db_s *dbp, const query_s *qi);
