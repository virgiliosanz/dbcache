#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct db db_s;

bool mysql_alloc(db_s *db);
void mysql_free(db_s *db);
