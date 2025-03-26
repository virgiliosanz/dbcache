#pragma once
#include <dbcache/db/common.h>
#include <dbcache/query.h>

bool pgsql_alloc(db_protocol_s *dbp);
void pgsql_free(db_protocol_s *dbp);
void pgsql_client_req(db_protocol_s *dbp, const char *buff, const size_t n);
void pgsql_server_req(db_protocol_s *dbp, const char *buff, const size_t n);
bool pgsql_valid_tables(db_protocol_s *dbp, const query_info_s *qi);
