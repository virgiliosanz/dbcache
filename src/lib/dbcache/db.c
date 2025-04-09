#include <stdint.h>
#include <string.h>
#include <sys/time.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/generics.h>

#include <dbcache/config.h>

#include <dbcache/cache.h>
#include <dbcache/db.h>
#include <dbcache/lua.h>
#include <dbcache/monitor.h>
#include <dbcache/proxy.h>
#include <dbcache/query.h>
#include <dbcache/redis.h>
/* #include <dbcache/db/debug.h> */
/* #include <dbcache/db/db2.h> */
/* #include <dbcache/db/mssql.h> */
/* #include <dbcache/db/mysql.h> */
/* #include <dbcache/db/oracle.h> */
#include <dbcache/db/pgsql.h>

static bool db_is_cacheable(db_s *db, const query_s *qi);
static void db_implementation_alloc(db_s *db, const config_s *cfg);
static void db_implementation_free(db_s *db);
static bool db_new_session(db_s *db, const query_s *qi);
static void db_end_session(db_s *db);
static void db_callbacks_cp(conf_callback_s *to, const conf_callback_s *from);
static void db_callbacks_free(conf_callback_s *to);

#define SEP "=========================== %s =========================="

db_s *db_new(size_t conn_id, proxy_s *proxy, struct bufferevent *client_bev,
             struct bufferevent *server_bev)

{
        db_s *db = 0;
        config_s *cfg = 0;

        warn_if(proxy == NULL, DBC_ERR_NULL_PTR);
        warn_if(proxy->cfg == NULL, DBC_ERR_NULL_PTR);

        cfg = proxy->cfg;
        db = ALLOC_INIT(db_s, {.net = {.conn_id = conn_id,
                                       .proxy = proxy,
                                       .client_bev = client_bev,
                                       .server_bev = server_bev},
                               .impl = {.db_data = 0},
                               .session = {.cached = false}});
        error_if(db == NULL, error, DBC_ERR_NOMEM);

        db->session.qi = query_alloc();
        error_if(db->session.qi == NULL, error, DBC_ERR_NOMEM);
        db->session.qi->is_db_internal = true;

        db->session.server_data = ds_alloc(BEV_BUFFER_SIZE);
        error_if(db->session.server_data == NULL, error, DBC_ERR_NOMEM);

        // TODO: Pensar como hacer todo esto de manera asíncrona
        db->redis = redis_new(&cfg->redis);
        error_if(db->redis == NULL, error, "Cannot connect to redis...");

        db->cache = cache_new(cfg->redis.key_prefix, db->redis);
        error_if(db->cache == NULL, error, DBC_ERR_NOMEM);

        db->mon = monitor_new(cfg->redis.key_prefix, db->redis);
        error_if(db->mon == NULL, error, DBC_ERR_NOMEM);

        db->session.from_cache = ds_alloc(BEV_BUFFER_SIZE);
        error_if(db->session.from_cache == NULL, error, DBC_ERR_NOMEM);

        db_implementation_alloc(db, cfg);

        db_callbacks_cp(db->lua.cbs, cfg->callbacks);
        db->lua.L = lua_new_state();
        error_if(db->lua.L == NULL, error, DBC_ERR_NOMEM);
        lua_load_callbacks(db->lua.L, cfg->callbacks);

        db->lua.session = lua_db_session_alloc(db->cache, db->mon);
        error_if(!db->lua.session, error, DBC_ERR_NOMEM);

        return db;

error:
        db_free(db);
        return NULL;
}

void db_free(db_s *db)
{
        if (!db)
                return;

        query_free(db->session.qi);
        cache_free(db->cache);
        monitor_free(db->mon);
        ds_free(db->session.server_data);
        ds_free(db->session.from_cache);
        db_callbacks_free(db->lua.cbs);
        lua_close(db->lua.L);
        lua_db_session_free(db->lua.session);
        redisFree(db->redis);
        db_implementation_free(db);

        ALLOC_FREE(db);
}

/**
 * This functions is called from db implementation client_req. If there were new
 * sql...
 */
void db_client_request(db_s *db, const char *stream, const size_t n,
                       const bool sql_found, const query_s *qi)
{

        db->session.cached = false;
        if (sql_found) {
                db_end_session(db);
                db->session.cached = db_new_session(db, qi);
        }

        // Si no se ha servido de cache enviar al server
        if (!db->session.cached) {
                bufferevent_write(db->net.server_bev, stream, n);
                trace("key: %s fingerprint: %s - MISS!!", db->session.qi->key,
                      db->session.qi->fingerprint);
        }

        return;
}

/**
 * This functions is called from db implementation server_req.
 */
void db_server_request(db_s *db, const char *stream, const size_t n)
{
        if (!db->session.qi->is_db_internal &&
            db_is_cacheable(db, db->session.qi)) {
                ds_strncat(db->session.server_data, stream, n);
        }
        bufferevent_write(db->net.client_bev, stream, n);
}

double db_session_duration(db_s *db)
{
        return ((double)(db->session.end - db->session.start)) / CLOCKS_PER_SEC;
}

/************************************
 * Helper functions
 ************************************/
static bool db_new_session(db_s *db, const query_s *qi)
{

        db->session.start = clock();
        ds_reset(db->session.server_data);
        query_dup(db->session.qi, qi);

        if (db->session.qi->is_db_internal) {
                /* db->session.qi->type = QT_UNKNOWN; */
                goto emptycache;
        }

        trace(SEP, "NEW SESSION");
        trace("New query key: %s fingerprint: %s type: %s\n%s", qi->key,
              qi->fingerprint, query_type_str(qi->type), qi->query);
        if (!db_is_cacheable(db, db->session.qi))
                goto emptycache;

        // TODO: Si pasáramos a esto a asincrono. La llamada sería:
        // cache_load(db, db_cache_ok, db_cache_ko) check if we can reply from
        // cache
        bool has_cache_data =
            cache_load(db->cache, db->session.qi, db->session.from_cache);

        if (!has_cache_data)
                goto emptycache;

        if (ds_len(db->session.from_cache) < 1)
                goto emptycache;

        // Serve from cache
        bufferevent_write(db->net.client_bev, ds_str(db->session.from_cache),
                          ds_len(db->session.from_cache));
        /*
              for (ssize_t i = 0; i < dsa_len(db->session.from_cache); i++) {
                      bufferevent_write(db->net.client_bev,
                                        dsa_string_get(db->session.from_cache,
           i), dsa_string_len(db->session.from_cache, i));
              }
            */
        ds_reset(db->session.from_cache);
        db_end_session(db);

        trace("key: %s fingerprint: %s - HIT!!: %70s", db->session.qi->key,
              db->session.qi->fingerprint, db->session.qi->normalized);
        monitor_trace(db->mon, db->session.qi, true, db_session_duration(db));

        return true;

emptycache:
        return false;
}

static void db_end_session(db_s *db)
{
        if (!db->session.cached && !db->session.qi->is_db_internal) {
                if (!cache_fingerprint_stored(db->cache, db->session.qi)) {
                        cache_store_fingerprint(db->cache, db->session.qi);
                }
                lua_exec_callback(&db->lua.cbs[db->session.qi->type], db);
                db->session.end = clock();
                monitor_trace(db->mon, db->session.qi, false,
                              db_session_duration(db));
        }

        // reset sesion data
        db->session.cached = false;
        ds_reset(db->session.from_cache);
        ds_reset(db->session.server_data);
        db->session.end = clock();

        trace("Session duration: %g", db_session_duration(db));
        trace(SEP, "END SESSION");
}

static void db_implementation_alloc(db_s *db, const config_s *cfg)
{
        error_if(db == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cfg == NULL, error, DBC_ERR_NULL_PTR);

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
        pgsql_alloc(db);
        return;

error:
        return;
}

static void db_implementation_free(db_s *db)
{
        if (db->impl.free_db_data)
                db->impl.free_db_data(db);
}

static void db_callbacks_cp(conf_callback_s *to, const conf_callback_s *from)
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                to[i].last_modified = from[i].last_modified;
                to[i].func_name = strdup(from[i].func_name);
                to[i].lua_file = strdup(from[i].lua_file);
        }
}

static void db_callbacks_free(conf_callback_s *cbs)
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                ALLOC_FREE(cbs[i].func_name);
                ALLOC_FREE(cbs[i].lua_file);
        }
}

static bool db_is_cacheable(db_s *db, const query_s *qi)
{
        UNUSED(db);
        // Only select can be cached
        if (qi->type != QT_SELECT)
                return false;

        // If fingerprint or key are empty do not cache
        if (qi->fingerprint[0] == 0 || qi->key[0] == 0) {
                return false;
        }

        // If there is no tables it might be an internal query or an error
        // query...
        if (dsa_len(qi->tables) == 0)
                return false;

        return true;
}
