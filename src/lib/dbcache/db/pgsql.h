#pragma once
#include <dbcache/db.h>
#include <sds.h>
#include <stdbool.h>

bool pgsql_alloc(db_protocol_t *dbp);
bool pgsql_client_req(db_protocol_t *db, const char *stream, size_t n);
bool pgsql_server_req(db_protocol_t *db, const char *stream, size_t n);
void pgsql_free(db_protocol_t *dbp);
