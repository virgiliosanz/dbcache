#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/db/common.h>
#include <dbcache/lua.h>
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
static void db_protocol_new_session(db_protocol_s *dbp);
static void db_protocol_end_session(db_protocol_s *dbp);

#define SEP "=========================== %s =========================="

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

        dbp->observ = observability_new(proxy->cfg, proxy->inst);
        error_if(dbp->observ == NULL, error, "not memory");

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
        observability_free(dbp->observ);

        ALLOC_FREE(dbp);

        return;

error:
        return;
}

void db_protocol_client_request(db_protocol_s *dbp,
                                const sds      stream,
                                const bool     sql_found,
                                const char    *sql,
                                const char    *params)
{
        UNUSED(params);
        if (sql_found) {
                // End the previos session and act accordingly
                // if previous request has internal tables do not store info
                if (dbp->db.valid_tables(dbp, dbp->session.qi)) {
                        // Previous session wasn't cached -> call lua
                        if (!dbp->session.was_cached) {
                                if (!cache_fingerprint_stored(
                                        dbp->cache, dbp->session.qi)) {
                                        cache_store_fingerprint(
                                            dbp->cache, dbp->session.qi);
                                }
                                lua_exec_callback(dbp);

                                observability_trace(
                                    dbp->observ,
                                    dbp->session.qi,
                                    false,
                                    db_protocol_session_duration(dbp));
                        }
                }
                db_protocol_end_session(dbp);

                // Work on the new session -> cache or not
                db_protocol_new_session(dbp);
                query_parse(dbp->session.qi, sql);
                trace("New query: %s", sql);

                // If the new query has internal tables do not check the cache
                if (dbp->db.valid_tables(dbp, dbp->session.qi)) {

                        // check if we can reply from cache
                        dbp->session.was_cached = cache_aside(
                            dbp->cache, dbp->session.qi, dbp->net.client_bev);

                        if (dbp->session.was_cached) {
                                trace("key: %s fingerptint: %s - HIT!!",
                                      dbp->session.qi->key,
                                      dbp->session.qi->fingerprint);
                                db_protocol_end_session(dbp);
                                observability_trace(
                                    dbp->observ,
                                    dbp->session.qi,
                                    true,
                                    db_protocol_session_duration(dbp));
                                goto cached;
                        }
                }
                trace("key: %s fingerprint: %s - MISS!!",
                      dbp->session.qi->key,
                      dbp->session.qi->fingerprint);
        }

        bufferevent_write(dbp->net.server_bev, stream, sdslen(stream));

cached:
        return;
}

void db_protocol_server_request(db_protocol_s *dbp,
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

double db_protocol_session_duration(db_protocol_s *dbp)
{
        return ((double)(dbp->session.end - dbp->session.start)) /
               CLOCKS_PER_SEC;
}

/************************************
 * Helper functions
 ************************************/
static void db_protocol_new_session(db_protocol_s *dbp)
{
        sds_array_reset(dbp->session.streams);
        dbp->session.start = clock();
        trace(SEP, "NEW SESSION");
}

static void db_protocol_end_session(db_protocol_s *dbp)
{
        dbp->session.end = clock();
        trace("Session duration: %g", db_protocol_session_duration(dbp));
        trace(SEP, "END SESSION");
}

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
