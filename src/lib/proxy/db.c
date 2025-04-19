//#define DEBUG_HERE

#include <stdint.h>
#include <string.h>
#include <sys/time.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <common/generics.h>

#include <common/config.h>
#include <common/lua.h>
#include <common/redis.h>

#include <proxy/cache.h>
#include <proxy/db.h>
#include <proxy/monitor.h>
#include <proxy/proxy.h>
#include <proxy/query.h>
/* #include <proxy/db/debug.h> */
/* #include <proxy/db/db2.h> */
/* #include <proxy/db/mssql.h> */
/* #include <proxy/db/mysql.h> */
/* #include <proxy/db/oracle.h> */
#include <proxy/db/pgsql.h>

static bool db_is_cacheable(db_s *db, const query_s *qi);
static void db_implementation_alloc(db_s *db, const config_s *cfg);
static void db_implementation_free(db_s *db);
static void db_callbacks_cp(conf_callback_s *to, const conf_callback_s *from);
static void db_callbacks_free(conf_callback_s *to);
static void db_cache_aside_cb(redisAsyncContext *c, void *reply, void *data);

#define db_start_session(db)               \
        db->session.start = clock();       \
        ds_reset(db->session.server_data); \
        ds_reset(db->net.stream)

#define db_end_session(db) db->session.end = clock();

#define SEP "=========================== %s =========================="

db_s *db_new(size_t conn_id, proxy_s *proxy, struct bufferevent *client_bev,
             struct bufferevent *server_bev)

{
        db_s     *db  = 0;
        config_s *cfg = 0;

        warn_if(proxy == NULL, DBC_ERR_NULL_PTR);
        warn_if(proxy->cfg == NULL, DBC_ERR_NULL_PTR);

        cfg = proxy->cfg;
        db  = ALLOC_INIT(db_s, { .net     = { .conn_id    = conn_id,
                                              .proxy      = proxy,
                                              .client_bev = client_bev,
                                              .server_bev = server_bev },
                                 .impl    = { .db_data = 0 },
                                 .session = { .cached = false } });
        error_if(db == NULL, error, DBC_ERR_NOMEM);

        db->net.stream = ds_alloc(BEV_BUFFER_SIZE);
        error_if(db->net.stream == NULL, error, DBC_ERR_NOMEM);

        db->session.qi = query_alloc();
        error_if(db->session.qi == NULL, error, DBC_ERR_NOMEM);
        db->session.qi->is_db_internal = true;

        db->session.server_data = ds_alloc(BEV_BUFFER_SIZE);
        error_if(db->session.server_data == NULL, error, DBC_ERR_NOMEM);

        db->redis = redis_async_new(&cfg->redis, proxy->evbase);
        error_if(db->redis == NULL, error, "Cannot connect to redis...");

        db->cache = cache_new(cfg->redis.key_prefix, db->redis);
        error_if(db->cache == NULL, error, DBC_ERR_NOMEM);

        db->mon = monitor_new(cfg->redis.key_prefix, db->redis);
        error_if(db->mon == NULL, error, DBC_ERR_NOMEM);

        db_implementation_alloc(db, cfg);

        db_callbacks_cp(db->lua.cbs, cfg->callbacks);
        db->lua.L = lua_new_state();
        error_if(db->lua.L == NULL, error, DBC_ERR_NOMEM);
        lua_load_callbacks(db->lua.L, cfg->callbacks);

        db->lua.session = lua_db_session_alloc(db->cache, db->mon);
        error_if(!db->lua.session, error, DBC_ERR_NOMEM);

        monitor_connection_opened(db->mon);

        return db;

error:
        db_free(db);
        return NULL;
}

void db_free(db_s *db)
{
        if (!db) return;

        monitor_connection_closed(db->mon);

        ds_free(db->net.stream);
        query_free(db->session.qi);
        cache_free(db->cache);
        monitor_free(db->mon);
        ds_free(db->session.server_data);
        db_callbacks_free(db->lua.cbs);
        lua_close(db->lua.L);
        lua_db_session_free(db->lua.session);
        redisAsyncFree(db->redis);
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
        if (!sql_found) goto cannot_be_cached;

        // Lets see if we can cache the previous session and then reset the
        // session
        if (!db->session.qi->is_db_internal) {
                if (!db->session.cached) {
                        //TODO: Ver si esta llamada comprueba si existe el fingerprint
                        cache_store_fingerprint(db->cache, db->session.qi);
                        lua_exec_callback(&db->lua.cbs[db->session.qi->type],
                                          db);
                        db_end_session(db);
                        monitor_trace(db->mon, db->session.qi, false,
                                      db_session_duration(db));
                }
        }

        // new session
        db_start_session(db);
        db->session.cached = false;
        query_dup(db->session.qi, qi);

        if (db->session.qi->is_db_internal ||
            !db_is_cacheable(db, db->session.qi))
                goto cannot_be_cached;

        // Make the cache aside. All other logic goes in the callback
        // pass the stream data to the callback in db
        ds_strncpy(db->net.stream, stream, n);
        cache_load(db->cache, db->session.qi, db_cache_aside_cb, db);

        return;

// If we are here send request to the server.
cannot_be_cached:
        bufferevent_write(db->net.server_bev, stream, n);
        trace_if(sql_found, "key: %s fingerprint: %s - MISS!!",
                 db->session.qi->key, db->session.qi->fingerprint);

        return;
}

/**
 * This functions is called from db implementation server_req.
 */
void db_server_request(db_s *db, const char *stream, const size_t n)
{
        if (!db->session.qi->is_db_internal &&
            db_is_cacheable(db, db->session.qi))
        {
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
static void db_cache_aside_cb(redisAsyncContext *c, void *reply, void *data)
{
        db_s       *db = data;
        redisReply *r  = reply;
        error_if(r == NULL, cannot_cache,
                 "cannot get cache data from redis...: %s", c->errstr);

        //        if (r->type != REDIS_REPLY_STRING) {
        if (r->len > 0) {
                bufferevent_write(db->net.client_bev, r->str, r->len);
                db_end_session(db);

                trace("key: %s fingerprint: %s - HIT!!", db->session.qi->key,
                      db->session.qi->fingerprint);
                monitor_trace(db->mon, db->session.qi, true,
                              db_session_duration(db));

                db_start_session(db);
                db->session.cached = true;
                ds_reset(db->session.server_data);

                return;
        }
        //        }

cannot_cache:
        bufferevent_write(db->net.server_bev, ds_str(db->net.stream),
                          ds_len(db->net.stream));
        db->session.cached = false;
        trace("key: %s fingerprint: %s - MISS!!", db->session.qi->key,
              db->session.qi->fingerprint);

        return;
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
        if (db->impl.free_db_data) db->impl.free_db_data(db);
}

static void db_callbacks_cp(conf_callback_s *to, const conf_callback_s *from)
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                to[i].last_modified = from[i].last_modified;
                to[i].func_name     = strdup(from[i].func_name);
                to[i].lua_file      = strdup(from[i].lua_file);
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
        if (qi->type != QT_SELECT) return false;

        // If fingerprint or key are empty do not cache
        if (qi->fingerprint[0] == 0 || qi->key[0] == 0) {
                return false;
        }

        // If there is no tables it might be an internal query or an error
        // query...
        if (dsa_len(qi->tables) == 0) return false;

        return true;
}
