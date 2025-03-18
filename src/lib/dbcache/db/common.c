#include <core/dbg.h>
#include <core/memory.h>

#include <dbcache/db/common.h>
/* #include <dbcache/db/debug.h> */
/* #include <dbcache/db/db2.h> */
/* #include <dbcache/db/mssql.h> */
/* #include <dbcache/db/mysql.h> */
/* #include <dbcache/db/oracle.h> */
#include <dbcache/db/pgsql.h>
#include <stdint.h>
#include <sys/time.h>

static const char *DB_STMTS[] = {"select ",
                                 "insert ",
                                 "update ",
                                 "delete ",
                                 "create ",
                                 "alter ",
                                 "drop ",
                                 "call ",
                                 NULL};

static void db_alloc_brand_session(db_protocol_s *dbp, const config_s *cfg);

db_protocol_s *db_protocol_new(size_t              conn_id,
                               proxy_s            *proxy,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev)

{
        db_protocol_s *dbp = 0;

        warn_if(proxy == NULL, "proxy object is empty");
        warn_if(proxy->cfg == NULL, "config object is empty");

        dbp = ALLOC_INIT(db_protocol_s,
                         {.net = {.conn_id    = conn_id,
                                  .proxy      = proxy,
                                  .client_bev = client_bev,
                                  .server_bev = server_bev},
                          .db  = {.db_data = 0, .sql_stmts = DB_STMTS}});
        error_if(dbp == NULL, error, "not memory");

        dbp->session.qi = query_info_alloc();
        error_if(dbp->session.qi == NULL, error, "not memory");

        dbp->session.streams = sds_array_alloc(10);
        error_if(dbp->session.streams == NULL, error, "not memory");

        dbp->cache = cache_new(proxy->cfg, proxy->inst);
        error_if(dbp->cache == NULL, error, "not memory");

        db_alloc_brand_session(dbp, proxy->cfg);

        return dbp;

error:
        db_protocol_free(dbp);
        return NULL;
}

void db_protocol_free(db_protocol_s *dbp)
{
        error_if(dbp == NULL,
                 error,
                 "conn %d: protocol data empty",
                 dbp->net.conn_id);

        sds_array_free(dbp->session.streams);
        query_info_free(dbp->session.qi);

        if (dbp->db.free_db_data) dbp->db.free_db_data(dbp);

        cache_free(dbp->cache);

        ALLOC_FREE(dbp);

        return;

error:
        return;
}

void db_protocol_add_server_request(db_protocol_s *dbp,
                                    const char    *stream,
                                    const size_t   n)
{
        // Just store data for Selects and procedures
        if (dbp->session.qi->type != QT_SELECT ||
            dbp->session.qi->type == QT_PROCEDURE) {
                return;
        }

        dbp->session.streams = sds_array_add_s(dbp->session.streams, stream, n);
}

void db_protocol_new_session(db_protocol_s *dbp)
{
        sds_array_reset(dbp->session.streams);
        gettimeofday(&dbp->session.start, NULL);
}

void db_protocol_end_session(db_protocol_s *dbp)
{
        gettimeofday(&dbp->session.end, NULL);
}

/************************************
 * Helper functions
 ************************************/

static void db_alloc_brand_session(db_protocol_s *dbp, const config_s *cfg)
{
        error_if(dbp == NULL,
                 error,
                 "conn %d: protocol empty -> no db session",
                 dbp->net.conn_id);
        error_if(cfg == NULL,
                 error,
                 "conn %d: config empty -> no db session",
                 dbp->net.conn_id);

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
