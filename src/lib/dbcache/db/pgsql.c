#include <ahocorasick/ahocorasick.h>
#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/memory.h>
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
} pg_data_t;

#define pg_data_reset(data) (data)->found = false
#define pg_data_sql(data) ((pg_data_t *)(data))->sql

static void pg_aho_callback(void *arg, struct aho_match_t *m);
static void pg_aho_init(db_protocol_t *dbp);

#define SEP_D "\n=========================== %s ==========================\n"
#define SEP_S "--------------------------- %s --------------------------\n"
#define SEP_END                                                                \
    "==================================================================\n"

#define debug_proto(data, ...)                                                 \
    if (data->fp) {                                                            \
        fprintf(data->fp, __VA_ARGS__);                                        \
    }

bool pgsql_alloc(db_protocol_t *dbp)
{
    pg_data_t *data = 0;

    check(dbp, "protocol struct is empty");

    data = ALLOC_INIT(pg_data_t,
                      {.found = false, .sql = sdsempty(), .fp = dbp->debug_fp});
    check_mem(data);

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

    ALLOC_FREE(data);

error:
    return;
}

#define BEV_BUFFER_SIZE (4096)
bool pgsql_client_req(db_protocol_t *dbp, const char *buff, size_t n)
{
    pg_data_t *data = dbp->db_data;

    if (data->fp) {
        fprintf(data->fp, SEP_D, "FROM CLIENT");
        hexdump(data->fp, (uint8_t *)buff, n, 16);
        fprintf(data->fp, SEP_S, " ANALYSIS  ");
    }

    cache_add_request(dbp->cache, DIRECTION_CLIENT, buff, n);

    pg_data_reset(data);
    aho_findtext(&data->aho, buff, n);

    if (data->found) {
        db_call_lua_on_stmt(dbp);
        db_session_new(dbp, data->sql);
    }
    debug_proto(data, SEP_END);

    bufferevent_write(dbp->server_bev, buff, n);
    return true;
}

bool pgsql_server_req(db_protocol_t *dbp, const char *buff, size_t n)
{
    pg_data_t *data = dbp->db_data;

    if (data->fp) {
        fprintf(data->fp, SEP_D, "FROM SERVER");
        hexdump(data->fp, (uint8_t *)buff, n, 16);
        fprintf(data->fp, SEP_END);
    }

    // debug("conn %d: (server) adding %zu bytes to session", dbp->conn_id, n);
    cache_add_request(dbp->cache, DIRECTION_SERVER, buff, n);

    bufferevent_write(dbp->client_bev, buff, n);
    return true;
}

static void pg_aho_callback(void *arg, struct aho_match_t *m)
{
    check(arg, "no data comming....");
    db_protocol_t *pdb  = (db_protocol_t *)arg;
    pg_data_t     *data = pdb->db_data;
    if (data->found) return;

    data->found = true;
    sds stream  = cache_last_request(pdb->cache);
    data->sql =
        sdscpylen(data->sql, &stream[m->pos], sdslen(stream) - m->pos - 1);

    if (data->fp) {
        fprintf(data->fp,
                "[aho_callback] (match id: %d position: %llu length: %d)\n",
                m->id,
                m->pos,
                m->len);
        fprintf(data->fp, "[aho_callback] SQL: '%s'\n", data->sql);
    }
error:
    return;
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
    aho_register_match_callback(&data->aho, pg_aho_callback, dbp);

    return;

error:
    return;
}
