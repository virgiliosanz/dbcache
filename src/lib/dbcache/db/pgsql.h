#pragma once
#include <dbcache/db/common.h>

bool pgsql_alloc(db_protocol_s *dbp);
void pgsql_free(db_protocol_s *dbp);
void pgsql_client_req(db_protocol_s *dbp, const char *buff, size_t n);
void pgsql_server_req(db_protocol_s *dbp, const char *buff, size_t n);
