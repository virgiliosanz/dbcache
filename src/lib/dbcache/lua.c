#include <string.h>
#include <sys/stat.h>

#include <lauxlib.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/config.h>
#include <dbcache/db.h>
#include <dbcache/lua.h>
#include <dbcache/monitor.h>
#include <dbcache/query.h>

typedef struct lua_session {
  cache_s *cache;
  monitor_s *mon;
  query_s *qi;
  string_stack_s *streams;
  double duration;
} lua_session_s;

static void lua_load_callbacks(lua_State *L, conf_callback_s cb[QUERY_TYPES_N]);
static void load_lua_callback(lua_State *L, conf_callback_s *cb);
static void lua_register_functions(lua_State *L);
static void push_query_info(lua_State *L, const query_s *qi);
static time_t modified_time_for_file(const char *filename);

//
// Remmeber to make copies of query info and streams to lua_session_s to avoid
// race conditions. LUA scripts run in its own threat...
//
void lua_exec_callback(const conf_callback_s *cb, db_s *db) {
  error_if(db == NULL, error, "LUA session info is empty");
  error_if(cb == NULL, error, "No callback to call...");

  lua_session_s ls = {.cache = db->cache,
                      .mon = db->mon,
                      .duration = db_session_duration(db),
                      .qi = query_alloc(),
                      .streams = string_stack_alloc(4, BEV_BUFFER_SIZE)};
  error_if(NULL == ls.qi, error, "No Mem");
  error_if(NULL == ls.streams, error, "No Mem");

  query_dup(ls.qi, db->session.qi);
  string_stack_dup(ls.streams, db->session.streams);

  // Check the callback to call
  info("Calling lua for: %s - (%s - %s)", cb->func_name, ls.qi->fingerprint,
       ls.qi->key);

  info("SQL from lua:\n%s", ls.qi->query);

  lua_getglobal(db->lua.L, cb->func_name);
  error_if(lua_isfunction(db->lua.L, -1) == 0, error,
           "'%s' is not a valid lua function", cb->func_name);
  push_query_info(db->lua.L, ls.qi);

  lua_pushlightuserdata(db->lua.L, &ls);

  // call lua!
  int s = lua_pcall(db->lua.L, 2, 0, 0);
  debug("After lua call....");
  error_if(s != LUA_OK, error, "Error calling Lua function %s: %s\n",
           cb->func_name, lua_tostring(db->lua.L, -1));

  query_free(ls.qi);
  string_stack_free(ls.streams);
  return;

error:
  query_free(ls.qi);
  string_stack_free(ls.streams);
  lua_pop(db->lua.L, 1);
  return;
}

// TODO: crear una conexión a redis en db.s y dejar de usar hiredispool
// TODO: Reorganizar los tests con las nuevas funciones
lua_State *lua_new_state(conf_callback_s cbs[QUERY_TYPES_N]) {
  lua_State *L = luaL_newstate();
  error_if(L == NULL, error, "Cannot create lua state!!!");

  luaL_openlibs(L);

  lua_register_functions(L);
  lua_load_callbacks(L, cbs);

  return L;

error:
  lua_pop(L, 1);
  return NULL;
}

void lua_reload_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N]) {
  time_t mtime = 0;

  info("Reload callbacks");
  for (size_t i = 0; i < QUERY_TYPES_N; i++) {
    if (!cbs[i].lua_file)
      continue;
    if (strlen(cbs[i].lua_file) == 0)
      continue;

    mtime = modified_time_for_file(cbs[i].lua_file);
    if (cbs[i].last_modified < mtime) {
      info("reloading '%s' timestamps differ %ld < %ld", cbs[i].lua_file,
           cbs[i].last_modified, mtime);
      load_lua_callback(L, &cbs[i]);
    }
  }
}

// ===========================================================================
// Exported functions
// ===========================================================================
static int l_store_query(lua_State *L) {
  lua_session_s *cdata = lua_touserdata(L, 1);
  error_if(cdata == NULL, error, "data empty from lua");

  size_t ttl = luaL_checkinteger(L, 2);

  cache_store_query(cdata->cache, cdata->qi, cdata->streams, cdata->duration,
                    ttl);

  monitor_cached(cdata->mon, cdata->qi);

  return 0;

error:
  return luaL_error(L, "error getting cache data");
}

static int l_clean_for_table(lua_State *L) {
  lua_session_s *cdata = lua_touserdata(L, 1);
  error_if(cdata == NULL, error, "data empty from lua");

  error_if(!luaL_checkstring(L, 2), error, "table name is not comming");
  const char *table = luaL_checkstring(L, 2);

  cache_clean_for_table(cdata->cache, table);
  monitor_cleaned_by(cdata->mon, "table", table);

  return 0;

error:
  return luaL_error(L, "error getting cache data");
}

static int l_clean_for_type(lua_State *L) {
  lua_session_s *cdata = lua_touserdata(L, 1);
  error_if(cdata == NULL, error, "data empty from lua");

  cache_clean_for_fingerprint(cdata->cache, cdata->qi->fingerprint);
  monitor_cleaned_by(cdata->mon, "fingerprint", cdata->qi->fingerprint);

  return 0;

error:
  return luaL_error(L, "error getting cache data");
}

static int l_clean_query(lua_State *L) {
  lua_session_s *cdata = lua_touserdata(L, 1);
  error_if(cdata == NULL, error, "data empty from lua");

  cache_clean_query(cdata->cache, cdata->qi);

  return 0;

error:
  return luaL_error(L, "error getting cache data");
}

static int l_log(lua_State *L) {
  fprintf(stderr, "[LUA] %s - %s\n", dbg_time(), luaL_checkstring(L, 1));
  return 0;
}

// ===========================================================================
// Helper functions
// ===========================================================================
static void lua_register_functions(lua_State *L) {
  lua_register(L, "dbc_store_query", l_store_query);
  lua_register(L, "dbc_clean_queries_in_table", l_clean_for_table);
  lua_register(L, "dbc_clean_queries_of_type", l_clean_for_type);
  lua_register(L, "dbc_clean_query", l_clean_query);
  lua_register(L, "dbc_log", l_log);

  return;
}

static void push_query_info(lua_State *L, const query_s *qi) {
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
  for (size_t i = 0; i < string_stack_len(qi->tables); ++i) {
    lua_pushstring(L, string_stack_get(qi->tables, i));
    lua_rawseti(L, -2, i + 1);
  }
  lua_setfield(L, -2, "tables");
}

static time_t modified_time_for_file(const char *filename) {
  struct stat attr;
  if (stat(filename, &attr) == 0) {
    return attr.st_mtime;
  }
  return 0;
}

static void lua_load_callbacks(lua_State *L,
                               conf_callback_s cbs[QUERY_TYPES_N]) {
  for (size_t i = 0; i < QUERY_TYPES_N; i++) {
    load_lua_callback(L, &cbs[i]);
  }
}

static void load_lua_callback(lua_State *L, conf_callback_s *cb) {
  // No callback file to be read....
  if (!cb->lua_file)
    return;
  if (strlen(cb->lua_file) == 0)
    return;

  int s = luaL_dofile(L, cb->lua_file);
  error_if(s != LUA_OK, error, "Error loading '%s': %s\n", cb->lua_file,
           lua_tostring(L, -1));

  lua_getglobal(L, cb->func_name);
  error_if(!lua_isfunction(L, -1), error,
           "'%s is not a valid Lua function in '%s'\n", cb->func_name,
           cb->lua_file);

  cb->last_modified = modified_time_for_file(cb->lua_file);

error:
  lua_pop(L, 1); // Remove function from stack
  return;
}
