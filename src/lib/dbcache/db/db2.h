#pragma once

#include <dbcache/db.h>
#include <sds.h>
#include <stdbool.h>

bool db2_alloc(db_protocol_t *dbp);
bool db2_client_req(db_protocol_t *db, sds stream);
bool db2_server_req(db_protocol_t *db, sds stream);
void db2_free(db_protocol_t *dbp);
