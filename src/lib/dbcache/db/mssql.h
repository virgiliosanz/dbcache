#pragma once

#include <dbcache/db.h>
#include <sds.h>
#include <stdbool.h>

bool mssql_alloc(db_protocol_t *dbp);
bool mssql_client_req(db_protocol_t *db, const char *stream, size_t n);
bool mssql_server_req(db_protocol_t *db, const char *stream, size_t n);
void mssql_free(db_protocol_t *dbp);
