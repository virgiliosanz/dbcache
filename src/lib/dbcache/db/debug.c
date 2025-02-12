#include <core/hexdump.h>
#include <core/memory.h>
#include <dbcache/db/debug.h>
#include <dbcache/query.h>
#include <dbcache/sds.h>

// strcasecmp
/** Utility functions definition */
void print_query_info(FILE *out, const query_info_t *qi);

/********************************************************
 * DB Interfaz implementation
 * */
typedef struct debug_data {
    sds_array_t *strings;
} debug_data_t;

bool debug_alloc(db_protocol_t *dbp)
{
    debug_data_t *data =
        ALLOC_INIT(debug_data_t, {.strings = sds_array_alloc(16)});
    check_mem(data);
    check_mem(data->strings);

    dbp->db_data      = data;
    dbp->free_db_data = debug_free;
    dbp->client_req   = debug_client_req;
    dbp->server_req   = debug_server_req;

    return true;

error:
    debug_free(dbp->db_data);
    return false;
}

#define SEP_D "\n=========================== %s ==========================\n"
#define SEP_S "--------------------------- %s --------------------------\n"
#define SEP_END                                                                \
    "==================================================================\n"

#define FILE_OUT stdout

bool debug_client_req(db_protocol_t *dbp, const char *stream, size_t n)
{
    // Send data to server. In a real DB we should check first if there is data
    // in the cache

    // Write debug info to file
    fprintf(FILE_OUT, SEP_D, "FROM CLIENT");
    hexdump(FILE_OUT, (uint8_t *)stream, n, 16);
    fprintf(FILE_OUT, SEP_S, "  STRINGS  ");
    fflush(FILE_OUT);
    /*
        debug("conn_id %d: looking for strings in stream", dbp->conn_id);
        debug_data_t *dbg = dbp->db_data;
        dbg->strings      = db_strings(dbg->strings, (uint8_t *)stream, n);
        debug("conn_id %d: found %zu strings",
              dbp->conn_id,
              sds_array_len(dbg->strings));
        debug("From db_strings found: %zu", sds_array_len(dbg->strings));
        if (0 == sds_array_len(dbg->strings)) goto error;
        bool r = false;
        for (size_t i = 0; i < sds_array_len(dbg->strings); i++) {
            fprintf(FILE_OUT, "[%zu] %s\n", i, sds_array_get(dbg->strings, i));
            r = query_parse(dbp->session.qi, sds_array_get(dbg->strings, i));
            if (r) { // query found
                fprintf(FILE_OUT, SEP_S, "QUERY FOUND");
                print_query_info(FILE_OUT, dbp->session.qi);
                break;
            } else {
                debug("No queries found");
            }
        }
    error:
    */
    fprintf(FILE_OUT, SEP_END);
    debug("conn_id %d: sendig %zu bytes to server: %lu size stream",
          dbp->conn_id,
          n,
          strlen(stream));
    bufferevent_write(dbp->server_bev, stream, n);
    return true;
}

bool debug_server_req(db_protocol_t *dbp, const char *stream, size_t n)
{
    // Write debug info to file
    fprintf(FILE_OUT, SEP_D, "FROM SERVER");
    hexdump(FILE_OUT, (uint8_t *)stream, n, 16);
    fprintf(FILE_OUT, SEP_END);

    bufferevent_write(dbp->client_bev, stream, n);
    return true;
}

void debug_free(db_protocol_t *dbp)
{
    if (!dbp) return;
    if (!dbp->db_data) return;
    debug_data_t *data = dbp->db_data;
    if (data->strings) sds_array_free(data->strings);
    ALLOC_FREE(data);
}

/*********************************************************************
 * Utility functions
 */
void print_query_info(FILE *out, const query_info_t *qi)
{
    fprintf(FILE_OUT, "query: %s\n", qi->query);
    fprintf(FILE_OUT, "normalized: %s\n", qi->normalized);

    char *type;
    switch (qi->type) {
    case QT_SELECT:
        type = "select";
        break;
    case QT_INSERT:
        type = "insert";
        break;
    case QT_UPDATE:
        type = "update";
        break;
    case QT_DELETE:
        type = "delete";
        break;
    case QT_CREATE:
        type = "create";
        break;
    case QT_ALTER:
        type = "alter";
        break;
    case QT_PROCEDURE:
        type = "procedure";
        break;
    case QT_UNKNOWN:
    default:
        type = "?";
        break;
    }
    fprintf(out, "Type: (%d) %s\n", qi->type, type);
    fprintf(out, "key: %s\n", qi->key);
    fprintf(out, "fingerprint: %s\n", qi->fingerprint);
    fprintf(out, "%zu tables:\n", sds_array_len(qi->tables));
    for (size_t i = 0; i < sds_array_len(qi->tables); i++) {
        fprintf(out, "%s\n", sds_array_get(qi->tables, i));
    }
}
