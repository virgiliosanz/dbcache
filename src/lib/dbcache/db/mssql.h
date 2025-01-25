#pragma once

#include <dbcache/db.h>
#include <sds.h>
#include <stdbool.h>

bool mssql_alloc(db_protocol_t *dbp);
bool mssql_client_req(db_protocol_t *db, sds stream);
bool mssql_server_req(db_protocol_t *db, sds stream);
void mssql_free(db_protocol_t *dbp);
