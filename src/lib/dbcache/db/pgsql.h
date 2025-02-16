#pragma once
#include <dbcache/db/common.h>
#include <sds.h>
#include <stdbool.h>

bool pgsql_alloc(db_protocol_t *dbp);
void pgsql_free(db_protocol_t *dbp);
bool pgsql_client_req(db_protocol_t *dbp, const char *buff, size_t n);
bool pgsql_server_req(db_protocol_t *dbp, const char *buff, size_t n);
