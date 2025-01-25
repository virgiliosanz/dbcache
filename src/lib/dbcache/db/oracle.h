#pragma once
#include <dbcache/db.h>
#include <sds.h>
#include <stdbool.h>

bool oracle_alloc(db_protocol_t *dbp);
bool oracle_client_req(db_protocol_t *db, sds stream);
bool oracle_server_req(db_protocol_t *db, sds stream);
void oracle_free(db_protocol_t *dbp);
