#pragma once

#include <dbcache/db.h>
#include <sds.h>
#include <stdbool.h>

bool mysql_alloc(db_protocol_t *dbp);
bool mysql_client_req(db_protocol_t *db, const char *stream, size_t n);
bool mysql_server_req(db_protocol_t *db, const char *stream, size_t n);
void mysql_free(db_protocol_t *dbp);
