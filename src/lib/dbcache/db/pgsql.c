#include <core/memory.h>
#include <dbcache/db/pgsql.h>

// strcasecmp
// TODO: See what particular data is needed by pgsql
typedef struct pgsql_data {
    int i;
} pgsql_data_t;

bool pgsql_alloc(db_protocol_t *dbp)
{
    dbp->db_data = ALLOC_INIT(pgsql_data_t, {.i = 0});
    check_mem(dbp->db_data);
    dbp->free_db_data = pgsql_free;

    return true;

error:
    ALLOC_FREE(dbp->db_data);
    return false;
}

bool pgsql_client_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
bool pgsql_server_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
void pgsql_free(db_protocol_t *dbp) { ALLOC_FREE(dbp->db_data); }
