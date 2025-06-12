// #define DEBUG_HERE

#include <stdint.h>
#include <string.h>
#include <sys/time.h>

#include "config.h"
#include "db.h"
#include "db/debug.h"
#include "db/pgsql.h"
#include "dbg.h"
#include "dstrings.h"
#include "generics.h"
#include "lua.h"
#include "memory.h"
#include "proxy.h"
#include "query.h"
#include "redis.h"
/* #include <proxy/db/debug.h> */
/* #include <proxy/db/db2.h> */
/* #include <proxy/db/mssql.h> */
/* #include <proxy/db/mysql.h> */
/* #include <proxy/db/oracle.h> */

// TODO: Modificar el tiempo de ejecución de request a miliseconds (size_t)
static void _db_implementation_alloc(db_s *db, const config_s *cfg);
static void _db_implementation_free(db_s *db);

static bool _is_cacheable(const query_s *qi);
static void _copy_callbacks(conf_callback_s *to, const conf_callback_s *from);
static void _free_callbacks(conf_callback_s *to);
static void _cache_aside_cb(redisAsyncContext *c, void *reply, void *data);

#define reset_session(db)                                                               \
        db->session.start = clock();                                                    \
        ds_reset(db->session.server_data);                                              \
        query_reset(db->session.qi);                                                    \
        debug("conn: %d ------------------ new session ------------------------------", \
              db->net.conn_id);

db_s *db_new(proxy_s *proxy, const char *ip_addr,
             struct bufferevent *client_bev, struct bufferevent *server_bev)

{
        db_s     *db  = 0;
        config_s *cfg = 0;

        warn_if(proxy == NULL, DBC_ERR_NULL_PTR);
        warn_if(proxy->cfg == NULL, DBC_ERR_NULL_PTR);

        cfg = proxy->cfg;
        db  = ALLOC_INIT(db_s, { .net     = { .conn_id    = proxy->last_conn,
                                              .proxy      = proxy,
                                              .client_bev = client_bev,
                                              .server_bev = server_bev },
                                 .impl    = { .db_data = 0 },
                                 .session = { .cached = false } });
        error_if(db == NULL, error, DBC_ERR_NOMEM);

        if (ip_addr) {
                strcpy(db->net.ip_addr, ip_addr);
        } else {
                strcpy(db->net.ip_addr, "unknown_ip");
        }

        db->net.stream = ds_alloc(BEV_BUFFER_SIZE);
        error_if(db->net.stream == NULL, error, DBC_ERR_NOMEM);

        db->session.qi = query_alloc();
        error_if(db->session.qi == NULL, error, DBC_ERR_NOMEM);

        db->session.server_data = ds_alloc(BEV_BUFFER_SIZE);
        error_if(db->session.server_data == NULL, error, DBC_ERR_NOMEM);

        db->r = redis_async_alloc(&cfg->redis, proxy->evbase);
        error_if(db->r == NULL, error, "Cannot connect to redis...");

        _db_implementation_alloc(db, cfg);

        _copy_callbacks(db->lua.cbs, cfg->callbacks);
        db->lua.L = lua_new_state();
        error_if(db->lua.L == NULL, error, DBC_ERR_NOMEM);
        lua_load_callbacks(db->lua.L, cfg->callbacks);

        return db;

error:
        db_free(db);
        return NULL;
}

void db_free(db_s *db)
{
        if (!db) return;

        ds_free(db->net.stream);
        query_free(db->session.qi);
        ds_free(db->session.server_data);
        _free_callbacks(db->lua.cbs);
        lua_close(db->lua.L);
        _db_implementation_free(db);
        // redis_async_free(db->r);
        redis_async_start_closing(db->r);

        ALLOC_FREE(db);
}

/**
 * This functions is called from db implementation client_req. If there were new
 * sql...
 */
void db_client_request(db_s *db, const char *stream, const size_t n,
                       const bool sql_found, const query_s *qi)
{
        // NOTE: We supose that we get the complete query in just one stream... implement framing?

        // Lets see if we can cache the previous session
        if (db->session.qi->parse_ok && !db->session.cached) {
                cache_store_fingerprint(db->r, db->session.qi);
                debug("conn: %d Calling LUA callback: %s -> fingerprint: %s key: %s",
                      db->net.conn_id,
                      QUERY_TYPE_TO_STRING[db->session.qi->type],
                      db->session.qi->fingerprint, db->session.qi->key);
                lua_exec_callback(&db->lua.cbs[db->session.qi->type], db);

                monitor_trace(db->r, db->session.qi, false,
                              db_session_duration(db), db->net.ip_addr);
        }
        reset_session(db);
        db->session.cached = false;

        if (!sql_found) goto cannot_be_cached;

        debug("conn: %d New SQL! fingerprint: %s key: %s query: %s",
              db->net.conn_id, qi->fingerprint, qi->key, qi->query);

        if (!qi->parse_ok) goto cannot_be_cached;

        query_dup(db->session.qi, qi);

        if (!_is_cacheable(qi)) {
                goto cannot_be_cached;
        }

        // Make the cache aside. All other logic goes in the callback
        // pass the stream data to the callback in db
        ds_strncpy(db->net.stream, stream, n);
        cache_load(db->r, db->session.qi, _cache_aside_cb, db);

        return;

// If we are here send request to the server.
cannot_be_cached:
        db->session.cached = false;
        bufferevent_write(db->net.server_bev, stream, n);
        return;
}

/**
 * This functions is called from db implementation server_req.
 */
void db_server_request(db_s *db, const char *stream, const size_t n)
{
        bufferevent_write(db->net.client_bev, stream, n);

        // debug("conn: %d fingerprint: %s n: %zd query: %30s ",
        //       db->net.conn_id, db->session.qi->fingerprint, n,
        //       db->session.qi->normalized);

        debug("conn: %d [len: %zd (%zd) to add: %zd] fingerprint: %s key: %s",
              db->net.conn_id, ds_len(db->session.server_data),
              ds_capacity(db->session.server_data), n,
              db->session.qi->fingerprint, db->session.qi->key);

        if (db->session.qi->parse_ok && _is_cacheable(db->session.qi)) {
                ds_strncat(db->session.server_data, stream, n);
        }
        // ds_strncat(db->session.server_data, stream, n);
}

double db_session_duration(db_s *db)
{
        return ((double)(clock() - db->session.start)) / CLOCKS_PER_SEC;
}

/************************************
 * Helper functions
 ************************************/
static void _cache_aside_cb(redisAsyncContext *c, void *reply, void *data)
{
        db_s       *db = data;
        redisReply *r  = reply;

        db->session.cached = false;

        error_if(r == NULL, cannot_cache,
                 "cannot get cache data from redis...: %s", c->errstr);
        error_if(data == NULL, cannot_cache, "db is not comming....");

        if (r->len > 0) {
                bufferevent_write(db->net.client_bev, r->str, r->len);

                debug("conn: %d fingerprint: %s key: %s - HIT!!",
                      db->net.conn_id, db->session.qi->fingerprint,
                      db->session.qi->key);
                monitor_trace(db->r, db->session.qi, true,
                              db_session_duration(db), db->net.ip_addr);

                // reset_session(db);
                db->session.cached = true;

                return;
        }

cannot_cache:
        // trace("key: %s fingerprint: %s size: %zd - MISS!!", db->session.qi->key,
        //       db->session.qi->fingerprint, ds_len(db->net.stream));
        debug("conn: %d fingerprint: %s key: %s - MISS!!", db->net.conn_id,
              db->session.qi->fingerprint, db->session.qi->key);
        bufferevent_write(db->net.server_bev, ds_str(db->net.stream),
                          ds_len(db->net.stream));

        // reset_session(db);

        return;
}

static void _db_implementation_alloc(db_s *db, const config_s *cfg)
{
        error_if(db == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cfg == NULL, error, DBC_ERR_NULL_PTR);

        const char *brand = cfg->proxy.db_name;
        if (strcasecmp("pgsql", brand) == 0) {
                pgsql_alloc(db);

        } else {
                debug_alloc(db);
        }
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
        return;

error:
        return;
}

static void _db_implementation_free(db_s *db)
{
        if (db->impl.free_db_data) db->impl.free_db_data(db);
}

static void _copy_callbacks(conf_callback_s *to, const conf_callback_s *from)
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                to[i].last_modified = from[i].last_modified;
                to[i].func_name     = strdup(from[i].func_name);
                to[i].lua_file      = strdup(from[i].lua_file);
        }
}

static void _free_callbacks(conf_callback_s *cbs)
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                ALLOC_FREE(cbs[i].func_name);
                ALLOC_FREE(cbs[i].lua_file);
        }
}

static bool _is_cacheable(const query_s *qi)
{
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
