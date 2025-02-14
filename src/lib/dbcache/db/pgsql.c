#include "dbcache/db.h"
#include <ahocorasick/ahocorasick.h>
#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/memory.h>
#include <ctype.h>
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
    const char        *stream;
    size_t             n;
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

    data = ALLOC_INIT(pg_data_t, {.found = false, .sql = sdsempty()});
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
    if (!dbp) return;
    if (!dbp->db_data) return;

    pg_data_t *data = dbp->db_data;

    sdsfree(data->sql);
    aho_destroy(&data->aho);
    fclose(data->fp);
    ALLOC_FREE(data);
}

bool pgsql_client_req(db_protocol_t *dbp, const char *stream, size_t n)
{
    pg_data_t *data = dbp->db_data;

    fprintf(data->fp, SEP_D, "FROM CLIENT");
    hexdump(data->fp, (uint8_t *)stream, n, 16);
    fprintf(data->fp, SEP_S, "    SQL    ");

    debug("conn_id %d: looking for strings in stream", dbp->conn_id);
    pg_data_reset(data);
    data->stream = stream;
    data->n      = n;
    aho_findtext(&data->aho, stream, n);

    if (data->found) {
        fprintf(data->fp, "SQL: %s\n", data->sql);
        db_session_new(dbp, data->sql);
    }

    fprintf(data->fp, SEP_END);

    // TODO: build the cache logic
    bufferevent_write(dbp->server_bev, stream, n);
    return true;
}

bool pgsql_server_req(db_protocol_t *dbp, const char *stream, size_t n)
{
    pg_data_t *data = dbp->db_data;
    fprintf(data->fp, SEP_D, "FROM SERVER");
    hexdump(data->fp, (uint8_t *)stream, n, 16);
    fprintf(data->fp, SEP_END);

    bufferevent_write(dbp->client_bev, stream, n);
    fflush(data->fp);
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
    memcpy(&len, &data->stream[m->pos - 2], sizeof(uint16_t));
    len = ntohs(len);
    debug("[aho_callback] len = %d n = %zu", len, data->n);

    if (len > data->n) return;

    char c;
    sdsclear(data->sql);
    int j = 0;
    for (int i = 0; i < len; i++, j++) {
        if (j == PG_AHO_BUFFER_SIZE) {
            buffer[PG_AHO_BUFFER_SIZE] = 0;
            j                          = 0;

            data->sql = sdscatlen(data->sql, buffer, PG_AHO_BUFFER_SIZE);
        }

        c         = data->stream[m->pos + i];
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
        debug("adding: '%s' to trie", dbp->sql_stmts[i]);
        aho_add_match_text(
            &data->aho, dbp->sql_stmts[i], strlen(dbp->sql_stmts[i]));
    }
    aho_create_trie(&data->aho);
    aho_register_match_callback(&data->aho, pg_aho_callback, data);

    return;

error:
    return;
}
