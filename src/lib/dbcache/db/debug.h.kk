#pragma once

#include <dbcache/db/common.h>
#include <sds.h>
#include <stdbool.h>

bool debug_alloc(db_protocol_t *dbp);
bool debug_client_req(db_protocol_t *dbp, const char *stream, size_t n);
bool debug_server_req(db_protocol_t *dbp, const char *stream, size_t n);
void debug_free(db_protocol_t *dbp);
