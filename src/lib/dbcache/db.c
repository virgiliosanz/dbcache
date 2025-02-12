#include "query.h"
#include <core/dbg.h>
#include <core/memory.h>
#include <ctype.h>
#include <dbcache/cache.h>
#include <dbcache/db.h>
#include <dbcache/db/debug.h>
/* #include <dbcache/db/db2.h> */
/* #include <dbcache/db/mssql.h> */
/* #include <dbcache/db/mysql.h> */
#include <dbcache/db/oracle.h>
#include <dbcache/db/pgsql.h>
#include <dbcache/sds.h>
#include <stdint.h>
#include <strings.h>
#include <unistd.h>

static const char *DB_STMTS[] = {"select ",
                                 "insert ",
                                 "update ",
                                 "delete ",
                                 "create ",
                                 "alter ",
                                 "drop ",
                                 "call ",
                                 NULL};

#define DB_INITIAL_SESSION_REQUESTS (8)

static void db_alloc_brand_session(db_protocol_t *dbp, config_t *cfg);
static void db_session_free(db_session_t *sess);
static bool db_session_init(db_protocol_t *dbp);

db_protocol_t *db_protocol_new(size_t              conn_id,
                               config_t           *cfg,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev)
{
    db_protocol_t *dbp   = 0;
    cache_t       *cache = 0;

    check_debug(cfg, "config object is empty");
    check_debug(client_bev, "client buffer event object is empty");
    check_debug(server_bev, "server buffer event object is empty");

    cache = cache_new(cfg);
    check_mem(cache);

    dbp = ALLOC_INIT(db_protocol_t,
                     {
                         .conn_id = conn_id,
                         .cache   = cache,
                         .db_data = 0,
                     });
    check_mem(dbp);

    db_alloc_brand_session(dbp, cfg);

    dbp->session.qi = query_info_alloc();
    check_mem(dbp->session.qi);

    dbp->session.qi_prev = query_info_alloc();
    check_mem(dbp->session.qi_prev);

    bool r = db_session_init(dbp);
    check_debug(r, "conn %zu: error initializing session", conn_id);

    dbp->client_bev = client_bev;
    dbp->server_bev = server_bev;

    dbp->sql_stmts = DB_STMTS;

    // Lua
    dbp->lua     = cfg->lua;
    dbp->lua_cbs = cfg->callbacks;

    return dbp;

error:
    db_protocol_free(dbp);
    return NULL;
}

void db_protocol_free(db_protocol_t *dbp)
{
    check_debug(dbp, "conn %d: freeing protocol data", dbp->conn_id);

    cache_free(dbp->cache);
    db_session_free(&dbp->session);
    if (dbp->free_db_data) dbp->free_db_data(dbp);
    ALLOC_FREE(dbp);

    return;

error:
    return;
}

// Add request to the session and ensures there is enough room and acts
// accordingly
bool db_request_add(db_protocol_t *dbp, direction_t dir, sds stream)
{
    check_debug(dbp, "conn %d: protocol data is empty", dbp->conn_id);

    db_session_t *sess = &dbp->session;

    if (sess->requests_len == sess->requests_capacity) {
        size_t new_capacity = sess->requests_capacity * 2;

        sess->requests =
            realloc(sess->requests, new_capacity * sizeof(db_request_t));
        check_mem(sess->requests);

        for (size_t i = sess->requests_capacity; i < new_capacity; i++) {
            sess->requests[i].dir    = DIRECTION_UNKNOWN;
            sess->requests[i].stream = sdsempty();
            check_mem(sess->requests[i].stream);
        }
        sess->requests_capacity = new_capacity;
    }

    sess->requests[sess->requests_len].dir = dir;
    sess->requests[sess->requests_len].stream =
        sdscatsds(sess->requests[sess->requests_len].stream, stream);

    sess->requests_len++;

    return true;

error:
    return false;
}
/*
bool db_call_lua_for_session(db_protocol_t *dbp)
{
    query_info_t *qi = 0;

    lua_rawgeti(L, LUA_REGISTRYINDEX, db);
    lua_pushstring(L, data);

    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        log_err("Error in callback: %s", lua_tostring(L, -1));
        lua_pop(L, 1);
    }

    return true;
error:
    return false;
}
*/
void db_actions_for_session(db_protocol_t *dbp)
{

    // 1- Mover new query_t to old query_t
    dbp->session.qi_prev = dbp->session.qi;
    // 2- check with suer lua defined function what to do depending on type
    // 3- reset session requests.

    if (dbp->session.qi_prev != QT_UNKNOWN) {
    }
}

// restart the session by set curent num to 0. We do not delete the array to
// reuse in the future.
void db_session_new(db_protocol_t *dbp, sds sql)
{
    bool r = false;
    check_debug(dbp, "conn: %d protocol empty", dbp->conn_id);
    debug("conn: %d New sql: '%s'", dbp->conn_id, sql);

    db_actions_for_session(dbp);
    r = query_parse(dbp->session.qi, sql);
    if (!r) goto error;

    dbp->session.requests_len = 0;

error:
    return;
}

/************************************
 * Helper functions
 ************************************/

static void db_alloc_brand_session(db_protocol_t *dbp, config_t *cfg)
{
    check_debug(dbp, "conn %d: protocol empty -> no db session", dbp->conn_id);
    check_debug(cfg, "conn %d: config empty -> no db session", dbp->conn_id);

    const char *brand = cfg->proxy.db_name;

    if (strcasecmp("oracle", brand) == 0) {
        oracle_alloc(dbp);

        /* } else if (strcasecmp("db2", brand) == 0) { */
        /*     db2_alloc(dbp); */
        /**/
        /* } else if (strcasecmp("mssql", brand) == 0) { */
        /*     mssql_alloc(dbp); */
        /**/
        /* } else if (strcasecmp("mysql", brand) == 0) { */
        /*     mysql_alloc(dbp); */

    } else if (strcasecmp("pgsql", brand) == 0) {
        pgsql_alloc(dbp);

    } else {
        debug_alloc(dbp);
    }

    return;

error:
    return;
}

static bool db_session_init(db_protocol_t *dbp)
{
    check_debug(
        dbp, "conn %d: protocol data empty cannot init session", dbp->conn_id);

    db_session_t *sess = &dbp->session;

    sess->requests_len = 0;

    sess->requests = calloc(DB_INITIAL_SESSION_REQUESTS, sizeof(db_request_t));
    check_mem(sess->requests);

    for (size_t i = 0; i < sess->requests_capacity; i++) {
        sess->requests[i].stream = sdsempty();
        check_mem(sess->requests[i].stream);
    }

    return true;

error:
    return false;
}

static void db_session_free(db_session_t *sess)
{
    check_debug(sess, "session data empty");
    query_info_free(sess->qi);
    query_info_free(sess->qi_prev);

    check_debug(sess->requests, "No requests in session");
    for (size_t i = 0; i < sess->requests_capacity; i++) {
        sdsfree(sess->requests[i].stream);
    }

error:
    return;
}
