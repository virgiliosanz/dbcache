#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/db.h>
#include <dbcache/lua.h>
/* #include <dbcache/db/debug.h> */
/* #include <dbcache/db/db2.h> */
/* #include <dbcache/db/mssql.h> */
/* #include <dbcache/db/mysql.h> */
/* #include <dbcache/db/oracle.h> */
#include <dbcache/db/pgsql.h>
#include <stdint.h>
#include <sys/time.h>

static void db_alloc_brand_session(db_s *dbp, const config_s *cfg);
static void db_protocol_new_session(db_s *dbp);
static void db_protocol_end_session(db_s *dbp);

#define SEP "=========================== %s =========================="
#define INIT_CACHE_LEN (5)

db_s *db_new(size_t conn_id, proxy_s *proxy, struct bufferevent *client_bev,
             struct bufferevent *server_bev)

{
  db_s *dbp = 0;

  warn_if(proxy == NULL, "proxy object is empty");
  warn_if(proxy->cfg == NULL, "config object is empty");

  dbp = ALLOC_INIT(db_s, {.net = {.conn_id = conn_id,
                                  .proxy = proxy,
                                  .client_bev = client_bev,
                                  .server_bev = server_bev},
                          .impl = {.db_data = 0},
                          .session = {.was_cached = false}});
  error_if(dbp == NULL, error, "not memory");

  dbp->session.qi = query_info_alloc();
  error_if(dbp->session.qi == NULL, error, "not memory");

  dbp->session.streams = string_stack_alloc(10, BEV_BUFFER_SIZE);
  error_if(dbp->session.streams == NULL, error, "not memory");

  dbp->cache = cache_new(proxy->cfg, proxy->inst);
  error_if(dbp->cache == NULL, error, "not memory");

  dbp->observ = observability_new(proxy->cfg, proxy->inst);
  error_if(dbp->observ == NULL, error, "not memory");

  dbp->session.from_cache = string_stack_alloc(INIT_CACHE_LEN, BEV_BUFFER_SIZE);

  db_alloc_brand_session(dbp, proxy->cfg);

  dbp->lua = proxy->cfg->lua;
  for (size_t i = 0; i < QUERY_TYPES_N; i++) {
    dbp->lua_cbs[i] = &proxy->cfg->callbacks[i];
  }

  return dbp;

error:
  db_free(dbp);
  return NULL;
}

void db_free(db_s *dbp) {
  if (!dbp)
    return;

  query_info_free(dbp->session.qi);
  string_stack_free(dbp->session.streams);
  cache_free(dbp->cache);
  observability_free(dbp->observ);
  string_stack_free(dbp->session.from_cache);

  if (dbp->impl.free_db_data)
    dbp->impl.free_db_data(dbp);

  ALLOC_FREE(dbp);
}

void db_client_request(db_s *dbp, const char *stream, const size_t n,
                       const bool sql_found) {
  if (sql_found) {
    db_protocol_end_session(dbp);
    db_protocol_new_session(dbp);
  }

  if (!dbp->session.was_cached) {
    bufferevent_write(dbp->net.server_bev, stream, n);
  }

  return;
}

void db_server_request(db_s *dbp, const char *stream, const size_t n) {
  // TODO: Revisar esto para guardar el is_cacheable en dbp->session
  if (dbp->impl.is_cacheable(dbp, dbp->session.qi)) {
    dbp->session.streams = string_stack_push(dbp->session.streams, stream);
  }
  bufferevent_write(dbp->net.client_bev, stream, n);
}

double db_session_duration(db_s *dbp) {
  return ((double)(dbp->session.end - dbp->session.start)) / CLOCKS_PER_SEC;
}

/************************************
 * Helper functions
 ************************************/
static void db_protocol_new_session(db_s *dbp) {
  // TODO: Los params debería pasarlos a query_parse, para que lo tenga en
  // cuenta

  // 1- Finalize the previous session and act accordingly
  // 2- if previous request is not cacheable do not store info in redis
  // 3- Previous session wasn't cached -> call lua

  trace(SEP, "NEW SESSION");
  trace("New query key: %s fingerprint: %s type: %s\n%s", dbp->session.qi->key,
        dbp->session.qi->fingerprint,
        QUERY_TYPE_TO_STRING[dbp->session.qi->type], dbp->session.qi->query);

  dbp->session.was_cached = false;
  goto notcached;

  // If the new query has internal tables do not check the cache
  // and check if we can reply from cache
  if (!dbp->impl.is_cacheable(dbp, dbp->session.qi))
    goto notcached;

  dbp->session.was_cached =
      cache_load(dbp->cache, dbp->session.qi, dbp->session.from_cache);
  if (!dbp->session.was_cached)
    goto notcached;
  if (string_stack_len(dbp->session.from_cache) < 1)
    goto notcached;

  trace("key: %s fingeprint: %s - HIT!!", dbp->session.qi->key,
        dbp->session.qi->fingerprint);
  for (size_t i = 0; i < string_stack_len(dbp->session.from_cache); i++) {
    bufferevent_write(dbp->net.client_bev,
                      string_stack_get(dbp->session.from_cache, i),
                      string_stack_len_s(dbp->session.from_cache, i));
  }
  string_stack_reset(dbp->session.from_cache);

  db_protocol_end_session(dbp);
  observability_trace(dbp->observ, dbp->session.qi, true,
                      db_session_duration(dbp));

notcached:
  trace("key: %s fingerprint: %s - MISS!!", dbp->session.qi->key,
        dbp->session.qi->fingerprint);
  string_stack_reset(dbp->session.streams);
  dbp->session.start = clock();
}

static void db_protocol_end_session(db_s *dbp) {
  // Work on the new session -> cache or not
  if (!dbp->session.was_cached) {
    if (!cache_fingerprint_stored(dbp->cache, dbp->session.qi)) {
      cache_store_fingerprint(dbp->cache, dbp->session.qi);
    }

    lua_exec_callback(dbp->lua_cbs[dbp->session.qi->type], dbp);

    dbp->session.end = clock();

    observability_trace(dbp->observ, dbp->session.qi, false,
                        db_session_duration(dbp));
  }

  trace("Session duration: %g", db_session_duration(dbp));
  trace(SEP, "END SESSION");
}

static void db_alloc_brand_session(db_s *dbp, const config_s *cfg) {
  error_if(dbp == NULL, error, "conn %d: protocol empty -> no db session",
           dbp->net.conn_id);
  error_if(cfg == NULL, error, "conn %d: config empty -> no db session",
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
