#include <core/memory.h>
#include <dbcache/db/db2.h>

// strcasecmp
// TODO: See what particular data is needed by db2
typedef struct db2_data {
    int i;
} db2_data_t;

bool db2_alloc(db_protocol_t *dbp)
{
    dbp->db_data = ALLOC_INIT(db2_data_t, {.i = 0});
    check_mem(dbp->db_data);
    dbp->free_db_data = db2_free;

    return true;

error:
    ALLOC_FREE(dbp->db_data);
    return false;
}

// First try: do nothing
bool db2_client_req(db_protocol_t *dbp, const char *stream, size_t n)
{
    return true;
}
bool db2_server_req(db_protocol_t *dbp, const char *stream, size_t n)
{
    return true;
}
void db2_free(db_protocol_t *dbp) { ALLOC_FREE(dbp->db_data); }
