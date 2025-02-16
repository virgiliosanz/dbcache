#include <core/dbg.h>
#include <core/memory.h>
/* #include <ctype.h> */
#include <dbcache/cache.h>
#include <dbcache/db/common.h>
/* #include <dbcache/db/debug.h> */
/* #include <dbcache/db/db2.h> */
/* #include <dbcache/db/mssql.h> */
/* #include <dbcache/db/mysql.h> */
/* #include <dbcache/db/oracle.h> */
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
static void db_session_init(db_protocol_t *dbp);

db_protocol_t *db_protocol_new(size_t              conn_id,
                               config_t           *cfg,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev)

{
    db_protocol_t *dbp = 0;

    check_debug(cfg, "config object is empty");

    dbp = ALLOC_INIT(db_protocol_t,
                     {.conn_id    = conn_id,
                      .db_data    = 0,
                      .sql_stmts  = DB_STMTS,
                      .client_bev = client_bev,
                      .server_bev = server_bev,
                      .lua        = cfg->lua,
                      .lua_cbs    = cfg->callbacks});
    check_mem(dbp);

    dbp->cache = cache_new(cfg);
    check_mem(dbp->cache);

    dbp->session.qi = query_info_alloc();
    check_mem(dbp->session.qi);

    dbp->session.qi_prev = query_info_alloc();
    check_mem(dbp->session.qi_prev);

    db_alloc_brand_session(dbp, cfg);
    db_session_init(dbp);

    return dbp;

error:
    db_protocol_free(dbp);
    return NULL;
}

void db_protocol_free(db_protocol_t *dbp)
{
    check(dbp, "conn %d: protocol data empty", dbp->conn_id);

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
bool db_add_request(db_protocol_t *dbp,
                    direction_t    dir,
                    const char    *buff,
                    size_t         n)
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
        sdscpylen(sess->requests[sess->requests_len].stream, buff, n);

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

    // swap sessions so prev session is populated
    query_info_t *qi     = dbp->session.qi_prev;
    dbp->session.qi_prev = dbp->session.qi;
    dbp->session.qi      = qi;

    // Parse SQL and reset session
    debug("conn: %d New sql: '%s'", dbp->conn_id, sql);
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

    /*
        const char *brand = cfg->proxy.db_name;
        if (strcasecmp("oracle", brand) == 0) {
            oracle_alloc(dbp);

        } else if (strcasecmp("db2", brand) == 0) {
            db2_alloc(dbp);

        } else if (strcasecmp("mssql", brand) == 0) {
            mssql_alloc(dbp);

        } else if (strcasecmp("mysql", brand) == 0) {
            mysql_alloc(dbp);

        } else if (strcasecmp("pgsql", brand) == 0) {
            pgsql_alloc(dbp);

        } else {
            debug_alloc(dbp);
        }
    */
    pgsql_alloc(dbp);
    return;

error:
    return;
}

static void db_session_init(db_protocol_t *dbp)
{
    check_debug(
        dbp, "conn %d: protocol data empty cannot init session", dbp->conn_id);

    db_session_t *sess = &dbp->session;

    sess->requests_len = 0;

    sess->requests = calloc(DB_INITIAL_SESSION_REQUESTS, sizeof(db_request_t));
    check_mem(sess->requests);
    sess->requests_capacity = DB_INITIAL_SESSION_REQUESTS;

    for (size_t i = 0; i < sess->requests_capacity; i++) {
        sess->requests[i].stream = sdsempty();
        check_mem(sess->requests[i].stream);
    }

error:
    return;
}

static void db_session_free(db_session_t *sess)
{
    check_debug(sess, "session data empty");
    query_info_free(sess->qi_prev);
    query_info_free(sess->qi);

    debug("Freeing requests");
    check_debug(sess->requests, "No requests in session");
    for (size_t i = 0; i < sess->requests_capacity; i++) {
        sdsfree(sess->requests[i].stream);
    }

    ALLOC_FREE(sess->requests);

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

#define CREATE_FUNC_ON_ACTION(callback_name, callback)                         \
    static bool callback_name(db_protocol_t *dbp)                              \
    {                                                                          \
        lua_State *L = dbp->lua;                                               \
        lua_getglobal(L, callback.func_name);                                  \
        check(lua_isfunction(L, -1),                                           \
              "'%s' is not a valid lua function",                              \
              callback.func_name);                                             \
        push_query_info(L, dbp->session.qi_prev);                              \
                                                                               \
        int s = lua_pcall(L, 1, 1, 0);                                         \
        check(s == LUA_OK,                                                     \
              "Error calling Lua function %s: %s\n",                           \
              callback.func_name,                                              \
              lua_tostring(L, -1));                                            \
                                                                               \
        bool should_cache = false;                                             \
        if (lua_isboolean(L, -1)) {                                            \
            should_cache = lua_toboolean(L, -1);                               \
            lua_pop(L, 1);                                                     \
        }                                                                      \
                                                                               \
        return should_cache;                                                   \
                                                                               \
    error:                                                                     \
        lua_pop(L, 1);                                                         \
        return false;                                                          \
    }

CREATE_FUNC_ON_ACTION(db_call_lua_on_select, dbp->lua_cbs.on_select)
CREATE_FUNC_ON_ACTION(db_call_lua_on_insert, dbp->lua_cbs.on_insert)
CREATE_FUNC_ON_ACTION(db_call_lua_on_update, dbp->lua_cbs.on_update)
CREATE_FUNC_ON_ACTION(db_call_lua_on_delete, dbp->lua_cbs.on_delete)
CREATE_FUNC_ON_ACTION(db_call_lua_on_create, dbp->lua_cbs.on_create)
CREATE_FUNC_ON_ACTION(db_call_lua_on_alter, dbp->lua_cbs.on_alter)
CREATE_FUNC_ON_ACTION(db_call_lua_on_drop, dbp->lua_cbs.on_drop)
CREATE_FUNC_ON_ACTION(db_call_lua_on_procedure, dbp->lua_cbs.on_procedure)

#undef CREATE_FUNC_ON_ACTION

bool db_call_lua_on_prev_stmt(db_protocol_t *dbp)
{
    bool ret_val = false;

    switch (dbp->session.qi_prev->type) {
    case QT_SELECT:
        debug("conn %d: calling on select", dbp->conn_id);
        ret_val = db_call_lua_on_select(dbp);
        break;

    case QT_INSERT:
        debug("conn %d: calling on insert", dbp->conn_id);
        ret_val = db_call_lua_on_insert(dbp);
        break;

    case QT_UPDATE:
        debug("conn %d: calling on update", dbp->conn_id);
        ret_val = db_call_lua_on_update(dbp);
        break;

    case QT_DELETE:
        debug("conn %d: calling on delete", dbp->conn_id);
        ret_val = db_call_lua_on_delete(dbp);
        break;

    case QT_CREATE:
        debug("conn %d: calling on create", dbp->conn_id);
        ret_val = db_call_lua_on_create(dbp);
        break;

    case QT_ALTER:
        debug("conn %d: calling on alter", dbp->conn_id);
        ret_val = db_call_lua_on_alter(dbp);
        break;

    case QT_DROP:
        debug("conn %d: calling on drop", dbp->conn_id);
        ret_val = db_call_lua_on_drop(dbp);
        break;

    case QT_PROCEDURE:
        debug("conn %d: calling on select", dbp->conn_id);
        ret_val = db_call_lua_on_procedure(dbp);
        break;
    case QT_UNKNOWN:
        debug("conn %d: unknown", dbp->conn_id);
        ret_val = false;
        break;
    }

    return ret_val;
}
