#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct db    db_s;
typedef struct query query_s;

bool debug_alloc(db_s *db);
void debug_free(db_s *db);
