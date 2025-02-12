#include <ahocorasick/ahocorasick.h>
#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/memory.h>
#include <ctype.h>
#include <dbcache/db/oracle.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static char *stmts[] = {"select ",
                        "insert ",
                        "update ",
                        "delete ",
                        "create ",
                        "alter ",
                        "drop ",
                        "call ",
                        NULL};

typedef struct oracle_data {
    bool               found;
    sds                sql;
    size_t             pos;
    struct ahocorasick aho;
    size_t             stmt_type;
    FILE              *fp;
} ora_data_t;

bool oracle_alloc(db_protocol_t *dbp);
void oracle_free(db_protocol_t *dbp);

#define ora_data_reset(data) (data)->found = false
#define ora_data_sql(data) ((ora_data_t *)(data))->sql

static void ora_aho_callback(void *arg, struct aho_match_t *m);

#define SEP_D "\n=========================== %s ==========================\n"
#define SEP_S "--------------------------- %s --------------------------\n"
#define SEP_END                                                                \
    "==================================================================\n"

bool oracle_client_req(db_protocol_t *dbp, const char *stream, size_t n)
{
#define BUFFER_LEN 256
    char        buffer[BUFFER_LEN + 1] = {0};
    ora_data_t *data                   = dbp->db_data;

    fprintf(data->fp, SEP_D, "FROM CLIENT");
    hexdump(data->fp, (uint8_t *)stream, n, 16);
    fprintf(data->fp, SEP_S, "    SQL    ");

    /* debug("conn_id %d: looking for strings in stream", dbp->conn_id); */
    ora_data_reset(data);
    aho_findtext(&data->aho, stream, n);

    if (data->found) {
        /*
        fprintf(data->fp,
                "found %d at %zu -> %s\n",
                data->found,
                data->pos,
                stmts[data->stmt_type]);
        */
        uint16_t len = 0;
        memcpy(&len, &stream[data->pos - 2], sizeof(uint16_t));
        len = ntohs(len);
        debug("len = %d n = %zu", len, n);

        if (len > n) goto send_to_server;

        char c;
        sdsclear(data->sql);
        int j = 0;
        for (int i = 0; i < len; i++, j++) {
            if (j == BUFFER_LEN) {
                buffer[BUFFER_LEN] = 0;
                data->sql          = sdscatlen(data->sql, buffer, BUFFER_LEN);
                j                  = 0;
            }

            c         = stream[data->pos + i];
            buffer[j] = isspace(c) ? ' ' : c;
        }
        buffer[j] = 0;
        data->sql = sdscatlen(data->sql, buffer, j);

        fprintf(data->fp, "SQL: '%s'\n", data->sql);
    }
#undef BUFFER_LEN

send_to_server:
    fprintf(data->fp, SEP_END);

    // TODO: build the cache logic
    bufferevent_write(dbp->server_bev, stream, n);
    fflush(data->fp);
    return true;
}

bool oracle_server_req(db_protocol_t *dbp, const char *stream, size_t n)
{
    ora_data_t *data = dbp->db_data;
    fprintf(data->fp, SEP_D, "FROM SERVER");
    hexdump(data->fp, (uint8_t *)stream, n, 16);
    fprintf(data->fp, SEP_END);

    bufferevent_write(dbp->client_bev, stream, n);
    fflush(data->fp);
    return true;
}

bool oracle_alloc(db_protocol_t *dbp)
{
    ora_data_t *data = 0;

    check(dbp, "protocol struct is empty");

    data = ALLOC_INIT(
        ora_data_t,
        {.found = false, .sql = sdsempty(), .pos = -1, .stmt_type = -1});
    check_mem(data);

    aho_init(&data->aho);
    /* debug("Creating trie..."); */
    for (size_t i = 0; stmts[i] != NULL; i++) {
        aho_add_match_text(&data->aho, stmts[i], strlen(stmts[i]));
    }
    aho_create_trie(&data->aho);
    aho_register_match_callback(&data->aho, ora_aho_callback, data);

    char buffer[256];
    sprintf(buffer, "protocol_%d.log", dbp->conn_id);
    data->fp = fopen(buffer, "wt");

    dbp->db_data      = data;
    dbp->free_db_data = oracle_free;
    dbp->client_req   = oracle_client_req;
    dbp->server_req   = oracle_server_req;

    return true;

error:
    if (data) free(data);
    return false;
}

void oracle_free(db_protocol_t *dbp)
{
    if (!dbp) return;
    if (!dbp->db_data) return;

    ora_data_t *data = dbp->db_data;

    sdsfree(data->sql);
    aho_destroy(&data->aho);
    fclose(data->fp);
    ALLOC_FREE(data);
}

static void ora_aho_callback(void *arg, struct aho_match_t *m)
{
    ora_data_t *data = (ora_data_t *)arg;
    if (data->found) return;
    /*
      fprintf(data->fp,
              "(match id: %d position: %llu length: %d)\n",
              m->id,
              m->pos,
              m->len);
    */
    data->stmt_type = m->id;
    data->pos       = m->pos;
    data->found     = true;
}
