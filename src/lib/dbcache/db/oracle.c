#include <core/memory.h>
#include <dbcache/db/oracle.h>

// strcasecmp
// TODO: See what particular data is needed by oracle
typedef struct oracle_data {
    int i;
} oracle_data_t;

bool oracle_alloc(db_protocol_t *dbp)
{
    dbp->db_data = ALLOC_INIT(oracle_data_t, {.i = 0});
    check_mem(dbp->db_data);
    dbp->free_db_data = oracle_free;

    return true;

error:
    ALLOC_FREE(dbp->db_data);
    return false;
}

bool oracle_client_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
bool oracle_server_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
void oracle_free(db_protocol_t *dbp) { ALLOC_FREE(dbp->db_data); }
