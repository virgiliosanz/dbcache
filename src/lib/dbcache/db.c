#include <stdint.h>
#include <string.h>
#include <sys/time.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/config.h>
#include <dbcache/db.h>
#include <dbcache/lua.h>
#include <dbcache/query.h>
/* #include <dbcache/db/debug.h> */
/* #include <dbcache/db/db2.h> */
/* #include <dbcache/db/mssql.h> */
/* #include <dbcache/db/mysql.h> */
/* #include <dbcache/db/oracle.h> */
#include <dbcache/db/pgsql.h>

static bool db_is_cacheable(db_s *db, const query_s *qi);
static void db_implementation_alloc(db_s *db, const config_s *cfg);
static void db_implementation_free(db_s *db);
static bool db_new_session(db_s *db, const char *sql, const char *params,
                           const bool is_internal_sql);
static void db_end_session(db_s *db);
static void db_callbacks_cp(conf_callback_s *to, const conf_callback_s *from);
static void db_callbacks_free(conf_callback_s *to);

#define SEP "=========================== %s =========================="
#define INIT_CACHE_LEN (5)

db_s *db_new(size_t conn_id, proxy_s *proxy, struct bufferevent *client_bev,
             struct bufferevent *server_bev)

{
  db_s *db = 0;
  const config_s *cfg = 0;

  warn_if(proxy == NULL, "proxy object is empty");
  warn_if(proxy->cfg == NULL, "config object is empty");

  cfg = proxy->cfg;
  db = ALLOC_INIT(db_s,
                  {.net = {.conn_id = conn_id,
                           .proxy = proxy,
                           .client_bev = client_bev,
                           .server_bev = server_bev},
                   .impl = {.db_data = 0},
                   .session = {.cached = false, .is_internal_session = true}});
  error_if(db == NULL, error, "not memory");

  db->session.qi = query_alloc();
  error_if(db->session.qi == NULL, error, "not memory");

  db->session.streams = dsa_alloc(10, BEV_BUFFER_SIZE);
  error_if(db->session.streams == NULL, error, "not memory");

  db->redis = redis_new(&cfg->redis);
  error_if(db->redis == NULL, error, "Cannot connect to redis...");

  db->cache = cache_new(cfg, db->redis);
  error_if(db->cache == NULL, error, "not memory");

  db->mon = monitor_new(cfg, db->redis);
  error_if(db->mon == NULL, error, "not memory");

  db->session.from_cache = dsa_alloc(INIT_CACHE_LEN, BEV_BUFFER_SIZE);
  error_if(db->session.from_cache == NULL, error, "not memory");

  db_implementation_alloc(db, cfg);

  db_callbacks_cp(db->lua.cbs, cfg->callbacks);
  db->lua.L = lua_new_state(db->lua.cbs);
  error_if(db->lua.L == NULL, error, "not memory");

  return db;

error:
  db_free(db);
  return NULL;
}

void db_free(db_s *db) {
  if (!db)
    return;

  query_free(db->session.qi);
  dsa_free(db->session.streams);
  cache_free(db->cache);
  monitor_free(db->mon);
  dsa_free(db->session.from_cache);
  db_callbacks_free(db->lua.cbs);
  lua_close(db->lua.L);
  redisFree(db->redis);
  db_implementation_free(db);

  ALLOC_FREE(db);
}

/**
 * This functions is called from db implementation client_req. If there were new
 * sql...
 */
void db_client_request(db_s *db, const char *stream, const size_t n,
                       const char *sql, const char *params,
                       const bool is_internal_sql) {
  if (sql) {
    db_end_session(db);
    db->session.cached = db_new_session(db, sql, params, is_internal_sql);
  }

  if (db->session.cached) {
    trace("Data in cache -> key: %s fingerprint: %s data from cache: %zu",
          db->session.qi->key, db->session.qi->fingerprint,
          dsa_len(db->session.from_cache));

    for (size_t i = 0; i < dsa_len(db->session.from_cache); i++) {
      bufferevent_write(db->net.client_bev,
                        dsa_string_get(db->session.from_cache, i),
                        dsa_string_len(db->session.from_cache, i));
    }
    monitor_trace(db->mon, db->session.qi, true, db_session_duration(db));
    dsa_reset(db->session.from_cache);

    db_end_session(db);

  } else {
    bufferevent_write(db->net.server_bev, stream, n);
  }

  return;
}

/**
 * This functions is called from db implementation server_req.
 */
void db_server_request(db_s *db, const char *stream, const size_t n) {
  if (db_is_cacheable(db, db->session.qi)) {
    db->session.streams = dsa_push(db->session.streams, stream, n);
  }
  bufferevent_write(db->net.client_bev, stream, n);
}

double db_session_duration(db_s *db) {
  return ((double)(db->session.end - db->session.start)) / CLOCKS_PER_SEC;
}

/************************************
 * Helper functions
 ************************************/
static bool db_new_session(db_s *db, const char *sql, const char *params,
                           const bool is_internal_sql) {

  trace(SEP, "NEW SESSION");

  db->session.is_internal_session = is_internal_sql;
  if (db->session.is_internal_session)
    goto emptycache;

  query_parse(db->session.qi, sql, params);
  trace("New query key: %s fingerprint: %s type: %s\n%s", db->session.qi->key,
        db->session.qi->fingerprint, QUERY_TYPE_TO_STRING[db->session.qi->type],
        db->session.qi->query);

  // If the new query has internal tables do not check the cache
  if (!db_is_cacheable(db, db->session.qi))
    goto emptycache;

  // check if we can reply from cache
  bool has_cache_data =
      cache_load(db->cache, db->session.qi, db->session.from_cache);

  if (!has_cache_data)
    goto emptycache;

  if (dsa_len(db->session.from_cache) < 1)
    goto emptycache;

  // reset session daa
  dsa_reset(db->session.streams);
  db->session.start = clock();
  trace("key: %s fingerprint: %s - HIT!!", db->session.qi->key,
        db->session.qi->fingerprint);

  return true;

emptycache:
  trace("key: %s fingerprint: %s - MISS!!", db->session.qi->key,
        db->session.qi->fingerprint);
  return false;
}

static void db_end_session(db_s *db) {
  // Work on the new session -> cache or not
  if (!db->session.is_internal_session && !db->session.cached) {
    if (!cache_fingerprint_stored(db->cache, db->session.qi)) {
      cache_store_fingerprint(db->cache, db->session.qi);
    }

    lua_exec_callback(&db->lua.cbs[db->session.qi->type], db);
    db->session.end = clock();
    monitor_trace(db->mon, db->session.qi, false, db_session_duration(db));
  }

  // reset sesion data
  db->session.cached = false;
  dsa_reset(db->session.from_cache);
  dsa_reset(db->session.streams);
  db->session.end = clock();

  trace("Session duration: %g", db_session_duration(db));
  trace(SEP, "END SESSION");
}

static void db_implementation_alloc(db_s *db, const config_s *cfg) {
  error_if(db == NULL, error, "conn %d: protocol empty -> no db session",
           db->net.conn_id);
  error_if(cfg == NULL, error, "conn %d: config empty -> no db session",
           db->net.conn_id);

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

static void db_implementation_free(db_s *db) {
  if (db->impl.free_db_data)
    db->impl.free_db_data(db);
}

static void db_callbacks_cp(conf_callback_s *to, const conf_callback_s *from) {
  for (size_t i = 0; i < QUERY_TYPES_N; i++) {
    to[i].last_modified = from[i].last_modified;
    to[i].func_name = strdup(from[i].func_name);
    to[i].lua_file = strdup(from[i].lua_file);
  }
}

static void db_callbacks_free(conf_callback_s *cbs) {
  for (size_t i = 0; i < QUERY_TYPES_N; i++) {
    ALLOC_FREE(cbs[i].func_name);
    ALLOC_FREE(cbs[i].lua_file);
  }
}

static bool db_is_cacheable(db_s *db, const query_s *qi) {
  UNUSED(db);
  /* if (qi->type != QT_SELECT && qi->type != QT_PROCEDURE) */
  if (qi->type != QT_SELECT)
    return false;

  if (dsa_len(qi->tables) == 0)
    return false;

  return true;
}
