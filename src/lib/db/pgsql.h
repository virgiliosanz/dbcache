#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct db db_s;

bool pgsql_alloc(db_s *db);
void pgsql_free(db_s *db);
void pgsql_client_req(db_s *db, const char *buff, const size_t n);
void pgsql_server_req(db_s *db, const char *buff, const size_t n);
