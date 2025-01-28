#include <core/memory.h>
#include <dbcache/db/mssql.h>

// strcasecmp
// TODO: See what particular data is needed by mssql
typedef struct mssql_data {
    int i;
} mssql_data_t;

bool mssql_alloc(db_protocol_t *dbp)
{
    dbp->db_data = ALLOC_INIT(mssql_data_t, {.i = 0});
    check_mem(dbp->db_data);
    dbp->free_db_data = mssql_free;

    return true;

error:
    ALLOC_FREE(dbp->db_data);
    return false;
}

bool mssql_client_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
bool mssql_server_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
void mssql_free(db_protocol_t *dbp) { ALLOC_FREE(dbp->db_data); }
