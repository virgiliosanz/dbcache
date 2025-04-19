
#include <common/generics.h>

const char *QUERY_TYPE_TO_STRING[] = { "unknown", "select", "insert",
                                       "update",  "delete", "create",
                                       "alter",   "drop",   "procedure" };

const char *DBC_DB_TO_STRING[] = { "unknown", "PostgreSQL",    "MySQL",
                                   "IBM DB2", "MS SQL Server", "Oracle" };
