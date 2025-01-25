#pragma once
#include <dbcache/db.h>
#include <sds.h>
#include <stdbool.h>

bool pgsql_alloc(db_protocol_t *dbp);
bool pgsql_client_req(db_protocol_t *db, sds stream);
bool pgsql_server_req(db_protocol_t *db, sds stream);
void pgsql_free(db_protocol_t *dbp);
