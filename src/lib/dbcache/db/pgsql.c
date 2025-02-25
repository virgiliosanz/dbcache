#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <sds.h>

#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/memory.h>

#include <dbcache/db/common.h>
#include <dbcache/db/pgsql.h>

#include <ahocorasick/ahocorasick.h>

typedef struct pgsql_data {
    bool               sql_found;
    sds                sql;
    struct ahocorasick aho;
    sds                stream;
    bool               was_cached;
} pg_data_t;

#define pg_data_reset(data)                                                    \
    (data)->sql_found = false;                                                 \
    sdsclear((data)->stream);

static void pg_aho_callback(void *arg, struct aho_match_t *m);
static void pg_aho_init(db_protocol_t *dbp);

#define SEP_D "=========================== %s =========================="
#define SEP_S "--------------------------- %s --------------------------"
#define SEP_END                                                                \
    "=================================================================="

bool pgsql_alloc(db_protocol_t *dbp)
{
    pg_data_t *data = 0;

    error_if(dbp == NULL, error, "protocol struct is empty");

    data = ALLOC_INIT(pg_data_t,
                      {.sql_found  = false,
                       .sql        = sdsempty(),
                       .was_cached = false,
                       .stream     = sdsempty()});
    error_if(data == NULL, error, "not enough memory");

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
    error_if(dbp == NULL, error, "dbp is empty");
    error_if(dbp->db_data == NULL, error, "db data is empty");

    pg_data_t *data = dbp->db_data;

    sdsfree(data->sql);
    sdsfree(data->stream);
    aho_destroy(&data->aho);

    ALLOC_FREE(data);

error:
    return;
}

#define BEV_BUFFER_SIZE (4096)
bool pgsql_client_req(db_protocol_t *dbp, const char *buff, size_t n)
{
    pg_data_t *data = dbp->db_data;

    trace(SEP_D, "FROM CLIENT");
    debug_hexdump((uint8_t *)buff, n, 16);
    debug(SEP_S, " ANALYSIS  ");

    /*
    The first thing I need to do is check if I need to cache
    or perform any other action based on the previous request/session.
    So, it would make sense to execute the callbacks here.

    Next, if an sql is comming I need to create a new session/request
    Finally, I need to check if the data is in the cache
    for the new query and either send it to the client
    or let it pass through.
    */

    // Look for sql in the network stream
    pg_data_reset(data);
    data->stream = sdscatlen(data->stream, buff, n);
    aho_findtext(&data->aho, buff, n);

    if (data->sql_found) {
        trace("Calling exec lua for");
        if (!data->was_cached) {
            cache_exec_lua_callback(dbp->cache);
        }

        trace("Calling new session");
        cache_new_session(dbp->cache, data->sql);

        trace("Calling cache aside");
        data->was_cached = cache_aside(dbp->cache, dbp->client_bev);

        if (!data->was_cached) {
            trace("not cached: sending to server");
            bufferevent_write(dbp->server_bev, buff, n);
        }
    } else {
        trace("not sql found: sending to server");
        bufferevent_write(dbp->server_bev, buff, n);
    }

    trace(SEP_D, "END CLIENT");
    return true;
}

bool pgsql_server_req(db_protocol_t *dbp, const char *buff, size_t n)
{
    bufferevent_write(dbp->client_bev, buff, n);
    debug(SEP_D, "FROM SERVER");
    debug_hexdump((uint8_t *)buff, n, 16);
    debug(SEP_END);

    cache_add_server_request(dbp->cache, buff, n);
    return true;
}

static void pg_aho_callback(void *arg, struct aho_match_t *m)
{
    error_if(arg == NULL, error, "no data comming....");

    pg_data_t *data = (pg_data_t *)arg;
    if (data->sql_found) return;

    data->sql_found = true;
    data->sql       = sdscpylen(
        data->sql, &data->stream[m->pos], sdslen(data->stream) - m->pos - 1);

    debug("[aho_callback] (match id: %d position: %llu length: %d)\n",
          m->id,
          m->pos,
          m->len);
    trace("[aho_callback] SQL: '%s'\n", data->sql);

error:
    return;
}

static void pg_aho_init(db_protocol_t *dbp)
{
    pg_data_t *data = 0;
    error_if(dbp == NULL, error, "protocol data is empty");
    error_if(dbp->db_data == NULL, error, "db brand data is empty");
    error_if(dbp->sql_stmts == NULL, error, "sql stmts list is empty");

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
