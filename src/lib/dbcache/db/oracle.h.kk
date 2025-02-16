#pragma once
#include <dbcache/db/common.h>
#include <sds.h>
#include <stdbool.h>

bool oracle_alloc(db_protocol_t *dbp);
bool oracle_client_req(db_protocol_t *db, const char *stream, size_t n);
bool oracle_server_req(db_protocol_t *db, const char *stream, size_t n);
void oracle_free(db_protocol_t *dbp);
