#include <core/arrays.h>
#include <core/dbg.h>
#include <core/memory.h>
#include <core/sds.h>
#include <dbcache/cache.h>

#include <hiredis.h>

#include <dbcache/db/common.h>
/* #include <dbcache/db/debug.h> */
/* #include <dbcache/db/db2.h> */
/* #include <dbcache/db/mssql.h> */
/* #include <dbcache/db/mysql.h> */
/* #include <dbcache/db/oracle.h> */
#include <dbcache/db/pgsql.h>

static const char *DB_STMTS[] = {"select ",
                                 "insert ",
                                 "update ",
                                 "delete ",
                                 "create ",
                                 "alter ",
                                 "drop ",
                                 "call ",
                                 NULL};

static void db_alloc_brand_session(db_protocol_t *dbp, const config_t *cfg);

db_protocol_t *db_protocol_new(size_t              conn_id,
                               proxy_t            *proxy,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev)

{
    db_protocol_t *dbp = 0;

    warn_if(proxy == NULL, "proxy object is empty");
    warn_if(proxy->cfg == NULL, "config object is empty");

    dbp = ALLOC_INIT(db_protocol_t,
                     {
                         .conn_id    = conn_id,
                         .proxy      = proxy,
                         .db_data    = 0,
                         .sql_stmts  = DB_STMTS,
                         .client_bev = client_bev,
                         .server_bev = server_bev,
                     });
    error_if(dbp == NULL, error, "not enough memory");

    dbp->cache = cache_new(proxy->cfg, proxy->inst);
    error_if(dbp->cache == NULL, error, "not enough memory");

    db_alloc_brand_session(dbp, proxy->cfg);

    return dbp;

error:
    db_protocol_free(dbp);
    return NULL;
}

void db_protocol_free(db_protocol_t *dbp)
{
    error_if(dbp == NULL, error, "conn %d: protocol data empty", dbp->conn_id);

    if (dbp->free_db_data) dbp->free_db_data(dbp);

    cache_free(dbp->cache);

    ALLOC_FREE(dbp);

    return;

error:
    return;
}

/************************************
 * Helper functions
 ************************************/

static void db_alloc_brand_session(db_protocol_t *dbp, const config_t *cfg)
{
    error_if(dbp == NULL,
             error,
             "conn %d: protocol empty -> no db session",
             dbp->conn_id);
    error_if(cfg == NULL,
             error,
             "conn %d: config empty -> no db session",
             dbp->conn_id);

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
