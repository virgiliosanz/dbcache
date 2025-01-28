#include <core/memory.h>
#include <dbcache/db/mysql.h>

// strcasecmp
// TODO: See what particular data is needed by mysql
typedef struct mysql_data {
    int i;
} mysql_data_t;

bool mysql_alloc(db_protocol_t *dbp)
{
    dbp->db_data = ALLOC_INIT(mysql_data_t, {.i = 0});
    check_mem(dbp->db_data);
    dbp->free_db_data = mysql_free;

    return true;

error:
    ALLOC_FREE(dbp->db_data);
    return false;
}

bool mysql_client_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
bool mysql_server_req(db_protocol_t *db, const char *stream, size_t n)
{
    return true;
}
void mysql_free(db_protocol_t *dbp) { ALLOC_FREE(dbp->db_data); }
