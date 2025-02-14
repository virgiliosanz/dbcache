#include "config.h"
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

#define DB_INITIAL_SESSION_REQUESTS (4)

static void db_alloc_brand_session(db_protocol_t *dbp, config_t *cfg);
static void db_session_free(db_session_t *sess);
static bool db_session_init(db_protocol_t *dbp);
static void db_actions_for_session(db_protocol_t *dbp);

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
                         .conn_id   = conn_id,
                         .cache     = cache,
                         .db_data   = 0,
                         .sql_stmts = DB_STMTS,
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

// restart the session by set curent num to 0. We do not delete the array to
// reuse in the future.
void db_session_new(db_protocol_t *dbp, sds sql)
{
    check_debug(dbp, "conn: %d protocol empty", dbp->conn_id);
    debug("conn: %d New sql: '%s'", dbp->conn_id, sql);

    db_actions_for_session(dbp);

    query_parse(dbp->session.qi, sql);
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

static void push_query_info(lua_State *L, const query_info_t *qi)
{
    lua_newtable(L);

    lua_pushinteger(L, qi->type);
    lua_setfield(L, -2, "type");

    lua_pushstring(L, qi->query);
    lua_setfield(L, -2, "query");

    lua_pushstring(L, qi->normalized);
    lua_setfield(L, -2, "normalized");

    lua_pushstring(L, qi->key);
    lua_setfield(L, -2, "key");

    lua_pushstring(L, qi->fingerprint);
    lua_setfield(L, -2, "fingerprint");

    lua_newtable(L);
    for (size_t i = 0; i < sds_array_len(qi->tables); ++i) {
        lua_pushstring(L, sds_array_get(qi->tables, i));
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "tables");
}

static bool db_call_on_select(db_protocol_t *dbp)
{
    conf_callback_t *cb = &dbp->lua_cbs.on_select;
    lua_State       *L  = dbp->lua;

    debug("conn: %d [on_select] - Calling lua", dbp->conn_id);
    lua_getglobal(L, cb->func_name);
    check(lua_isfunction(L, -1),
          "'%s' is not a valid lua function",
          cb->func_name);

    push_query_info(L, dbp->session.qi_prev);

    debug("conn: %d [on_select] - calling lua:", dbp->conn_id);
    // 2 params and 1 result value
    int s = lua_pcall(L, 1, 1, 0);
    check(s == LUA_OK,
          "Error calling Lua function %s: %s\n",
          cb->func_name,
          lua_tostring(L, -1));

    // get return value from lua stack
    bool should_cache = false;
    if (lua_isboolean(L, -1)) {
        should_cache = lua_toboolean(L, -1);
        lua_pop(L, 1); // Remove result from stack
    }

    return should_cache;

error:
    lua_pop(L, 1); // Remove error message from stack

    return false;
}

#define CREATE_FUNC_ON_ACTION(callback_name, callback)                         \
    static void callback_name(db_protocol_t *dbp)                              \
    {                                                                          \
        lua_State *L = dbp->lua;                                               \
        lua_getglobal(L, callback.func_name);                                  \
        check(lua_isfunction(L, -1),                                           \
              "'%s' is not a valid lua function",                              \
              callback.func_name);                                             \
        push_query_info(L, dbp->session.qi_prev);                              \
                                                                               \
        int s = lua_pcall(L, 1, 0, 0);                                         \
        check(s == LUA_OK,                                                     \
              "Error calling Lua function %s: %s\n",                           \
              callback.func_name,                                              \
              lua_tostring(L, -1));                                            \
        return;                                                                \
                                                                               \
    error:                                                                     \
        lua_pop(L, 1);                                                         \
        return;                                                                \
    }

CREATE_FUNC_ON_ACTION(db_call_on_insert, dbp->lua_cbs.on_insert)
CREATE_FUNC_ON_ACTION(db_call_on_update, dbp->lua_cbs.on_update)
CREATE_FUNC_ON_ACTION(db_call_on_delete, dbp->lua_cbs.on_delete)
CREATE_FUNC_ON_ACTION(db_call_on_create, dbp->lua_cbs.on_create)
CREATE_FUNC_ON_ACTION(db_call_on_alter, dbp->lua_cbs.on_alter)
CREATE_FUNC_ON_ACTION(db_call_on_drop, dbp->lua_cbs.on_drop)
CREATE_FUNC_ON_ACTION(db_call_on_procedure, dbp->lua_cbs.on_procedure)

#undef CREATE_FUNC_ON_ACTION

static void db_actions_for_session(db_protocol_t *dbp)
{
    dbp->session.qi_prev = dbp->session.qi;

    switch (dbp->session.qi_prev->type) {
    case QT_SELECT:
        debug("conn %d: calling on select", dbp->conn_id);
        bool should_cache = db_call_on_select(dbp);
        if (should_cache) {
            debug("conn id: %d - Query id '%s' be cached",
                  dbp->conn_id,
                  dbp->session.qi_prev->key);
        } else {
            debug("coin_id: %d - Query id %s NOT to be cached",
                  dbp->conn_id,
                  dbp->session.qi_prev->key);
        }
        break;

    case QT_INSERT:
        debug("conn %d: calling on insert", dbp->conn_id);
        db_call_on_insert(dbp);
        break;

    case QT_UPDATE:
        debug("conn %d: calling on update", dbp->conn_id);
        db_call_on_update(dbp);
        break;

    case QT_DELETE:
        debug("conn %d: calling on delete", dbp->conn_id);
        db_call_on_delete(dbp);
        break;

    case QT_CREATE:
        debug("conn %d: calling on create", dbp->conn_id);
        db_call_on_create(dbp);
        break;

    case QT_ALTER:
        debug("conn %d: calling on alter", dbp->conn_id);
        db_call_on_alter(dbp);
        break;

    case QT_DROP:
        debug("conn %d: calling on drop", dbp->conn_id);
        db_call_on_drop(dbp);
        break;

    case QT_PROCEDURE:
        debug("conn %d: calling on select", dbp->conn_id);
        db_call_on_procedure(dbp);
        break;
    case QT_UNKNOWN:
        debug("conn %d: unknown", dbp->conn_id);
        break;
    }
}
