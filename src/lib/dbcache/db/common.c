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
static void db_open_debug_log(db_protocol_t *dbp, const config_t *cfg);

db_protocol_t *db_protocol_new(size_t              conn_id,
                               config_t           *cfg,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev)

{
    db_protocol_t *dbp = 0;

    check_debug(cfg, "config object is empty");

    dbp = ALLOC_INIT(db_protocol_t,
                     {
                         .conn_id    = conn_id,
                         .debug_fp   = 0,
                         .db_data    = 0,
                         .sql_stmts  = DB_STMTS,
                         .client_bev = client_bev,
                         .server_bev = server_bev,
                     });
    check_mem(dbp);

    if (cfg->debug.level > 0) {
        db_open_debug_log(dbp, cfg);
    }

    dbp->cache = cache_new(cfg);
    check_mem(dbp->cache);

    db_alloc_brand_session(dbp, cfg);

    return dbp;

error:
    db_protocol_free(dbp);
    return NULL;
}

void db_protocol_free(db_protocol_t *dbp)
{
    check(dbp, "conn %d: protocol data empty", dbp->conn_id);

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

static void db_open_debug_log(db_protocol_t *dbp, const config_t *cfg)
{
    sds fname = sdscatprintf(
        sdsempty(), "%s/protocol_%d.log", cfg->debug.logs_path, dbp->conn_id);
    check_mem(fname);

    dbp->debug_fp = fopen(fname, "wt");
    check(dbp->debug_fp, "cannot open: %s", fname);

    sdsfree(fname);
    return;

error:
    sdsfree(fname);
    if (dbp->debug_fp) fclose(dbp->debug_fp);
}
