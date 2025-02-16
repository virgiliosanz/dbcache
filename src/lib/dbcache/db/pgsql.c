#include <ahocorasick/ahocorasick.h>
#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/memory.h>
#include <ctype.h>
#include <dbcache/db/common.h>
#include <dbcache/db/pgsql.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

typedef struct pgsql_data {
    bool               found;
    sds                sql;
    struct ahocorasick aho;
    FILE              *fp;
    db_request_t      *sess;
} pg_data_t;

#define pg_data_reset(data) (data)->found = false
#define pg_data_sql(data) ((pg_data_t *)(data))->sql

static void pg_aho_callback(void *arg, struct aho_match_t *m);
static void pg_aho_init(db_protocol_t *dbp);

#define SEP_D "\n=========================== %s ==========================\n"
#define SEP_S "--------------------------- %s --------------------------\n"
#define SEP_END                                                                \
    "==================================================================\n"

bool pgsql_alloc(db_protocol_t *dbp)
{
    pg_data_t *data = 0;

    check(dbp, "protocol struct is empty");

    data =
        ALLOC_INIT(pg_data_t, {.found = false, .sql = sdsempty(), .sess = 0});
    check_mem(data);

    char buffer[256];
    sprintf(buffer, "protocol_%d.log", dbp->conn_id);
    data->fp = fopen(buffer, "wt");

    dbp->db_data      = data;
    dbp->free_db_data = pgsql_free;
    dbp->client_req   = pgsql_client_req;
    dbp->server_req   = pgsql_server_req;

    debug("Calling pg_aho_init....");
    pg_aho_init(dbp);

    return true;

error:
    if (data) free(data);
    return false;
}

void pgsql_free(db_protocol_t *dbp)
{
    check(dbp, "dbp is empty");
    check(dbp->db_data, "db data is empty");
    pg_data_t *data = dbp->db_data;

    sdsfree(data->sql);

    aho_destroy(&data->aho);

    fclose(data->fp);

    ALLOC_FREE(data);

error:
    return;
}

#define BEV_BUFFER_SIZE (4096)
bool pgsql_client_req(db_protocol_t *dbp, const char *buff, size_t n)
{
    pg_data_t *data = dbp->db_data;

    fprintf(data->fp, SEP_D, "FROM CLIENT");
    hexdump(data->fp, (uint8_t *)buff, n, 16);

    debug("conn %d: (client) adding %zu bytes to session", dbp->conn_id, n);
    db_add_request(dbp, DIRECTION_CLIENT, buff, n);
    data->sess = &db_current_request(dbp);

    pg_data_reset(data);
    aho_findtext(&data->aho, buff, n);

    if (data->found) {
        fprintf(data->fp, SEP_S, "    SQL    ");
        fprintf(data->fp, "SQL: %s\n", data->sql);

        db_session_new(dbp, data->sql);
    }
    fprintf(data->fp, SEP_END);
    fflush(data->fp);

    bufferevent_write(dbp->server_bev, buff, n);
    return true;
}

bool pgsql_server_req(db_protocol_t *dbp, const char *buff, size_t n)
{
    pg_data_t *data = dbp->db_data;

    fprintf(data->fp, SEP_D, "FROM SERVER");
    hexdump(data->fp, (uint8_t *)buff, n, 16);
    fprintf(data->fp, SEP_END);
    fflush(data->fp);

    debug("conn %d: (server) adding %zu bytes to session", dbp->conn_id, n);
    db_add_request(dbp, DIRECTION_SERVER, buff, n);

    bufferevent_write(dbp->client_bev, buff, n);
    return true;
}

#define PG_AHO_BUFFER_SIZE (256)
static void pg_aho_callback(void *arg, struct aho_match_t *m)
{
    pg_data_t *data = (pg_data_t *)arg;

    if (data->found) return;
    data->found = true;
    fprintf(data->fp,
            "[aho_callback] (match id: %d position: %llu length: %d)\n",
            m->id,
            m->pos,
            m->len);

    char     buffer[PG_AHO_BUFFER_SIZE + 1] = {0};
    uint16_t len;
    memcpy(&len, &data->sess->stream[m->pos - 2], sizeof(uint16_t));
    len = ntohs(len);
    debug("[aho_callback] len = %d n = %zu", len, sdslen(data->sess->stream));

    if (len > sdslen(data->sess->stream)) return;

    char c;
    sdsclear(data->sql);
    int j = 0;
    for (int i = 0; i < len; i++, j++) {
        if (j == PG_AHO_BUFFER_SIZE) {
            buffer[PG_AHO_BUFFER_SIZE] = 0;
            j                          = 0;

            data->sql = sdscatlen(data->sql, buffer, PG_AHO_BUFFER_SIZE);
        }

        c         = data->sess->stream[m->pos + i];
        buffer[j] = isspace(c) ? ' ' : c;
    }
    buffer[j] = 0;
    data->sql = sdscatlen(data->sql, buffer, j);

    fprintf(data->fp, "SQL: '%s'\n", data->sql);
}

static void pg_aho_init(db_protocol_t *dbp)
{
    pg_data_t *data = 0;
    check(dbp, "protocol data is empty");
    check(dbp->db_data, "db brand data is empty");
    check(dbp->sql_stmts, "sql stmts list is empty");

    debug("Creating ahocorasick trie...");

    data = dbp->db_data;

    aho_init(&data->aho);
    for (size_t i = 0; dbp->sql_stmts[i] != NULL; i++) {
        aho_add_match_text(
            &data->aho, dbp->sql_stmts[i], strlen(dbp->sql_stmts[i]));
    }
    aho_create_trie(&data->aho);
    aho_register_match_callback(&data->aho, pg_aho_callback, data);

    return;

error:
    return;
}
