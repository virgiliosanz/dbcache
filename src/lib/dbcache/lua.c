#include "config.h"
#include <string.h>

#include <lauxlib.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/db.h>
#include <dbcache/lua.h>
#include <dbcache/observability.h>
#include <dbcache/query.h>

static void push_query_info(lua_State *L, const query_s *qi);

lua_State *lua_load_script(const char *file) {
  lua_State *L = luaL_newstate();
  error_if(L == NULL, error, "Cannot create lua state!!!");

  luaL_openlibs(L);

  debug("parsing lua %s", file);
  int res = luaL_dofile(L, file);
  error_if(res != LUA_OK, error, "Error reading lua_file '%s' : %s", file,
           lua_tostring(L, -1));

  return L;

error:
  lua_pop(L, 1);
  return NULL;
}

//
// Remmeber to make copies of query info and streams to lua_session_s to avoid
// race conditions. LUA scripts run in its own threat...
//
void lua_exec_callback(const conf_callback_s *cb, db_s *db) {
  lua_State *L = 0;
  error_if(db == NULL, error, "LUA session info is empty");
  error_if(cb == NULL, error, "No callback to call...");

  L = db->lua;
  lua_session_s ls = {.cache = db->cache,
                      .obs = db->observ,
                      .duration = db_session_duration(db),
                      .qi = query_info_alloc(),
                      .streams = string_stack_alloc(4, BEV_BUFFER_SIZE)};
  error_if(NULL == ls.qi, error, "No Mem");
  error_if(NULL == ls.streams, error, "No Mem");

  query_info_dup(ls.qi, db->session.qi);
  string_stack_dup(ls.streams, db->session.streams);

  // Check the callback to call
  info("Calling lua for: %s - (%s - %s)", cb->func_name, ls.qi->fingerprint,
       ls.qi->key);

  info("SQL from lua:\n%s", ls.qi->query);

  lua_getglobal(L, cb->func_name);
  error_if(lua_isfunction(L, -1) == 0, error,
           "'%s' is not a valid lua function", cb->func_name);
  push_query_info(L, ls.qi);

  lua_pushlightuserdata(L, &ls);

  // call lua!
  int s = lua_pcall(L, 2, 0, 0);
  debug("After lua call....");
  error_if(s != LUA_OK, error, "Error calling Lua function %s: %s\n",
           cb->func_name, lua_tostring(L, -1));

  query_info_free(ls.qi);
  string_stack_free(ls.streams);
  return;

error:
  query_info_free(ls.qi);
  string_stack_free(ls.streams);
  lua_pop(L, 1);
  return;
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

  observability_cached_query(cdata->obs, cdata->qi);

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
  observability_cleaned_by(cdata->obs, "table", table);

  return 0;

error:
  return luaL_error(L, "error getting cache data");
}

static int l_clean_for_type(lua_State *L) {
  lua_session_s *cdata = lua_touserdata(L, 1);
  error_if(cdata == NULL, error, "data empty from lua");

  cache_clean_for_fingerprint(cdata->cache, cdata->qi->fingerprint);
  observability_cleaned_by(cdata->obs, "fingerprint", cdata->qi->fingerprint);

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

void lua_register_functions(lua_State *L) {
  lua_register(L, "dbc_store_query", l_store_query);
  lua_register(L, "dbc_clean_queries_in_table", l_clean_for_table);
  lua_register(L, "dbc_clean_queries_of_type", l_clean_for_type);
  lua_register(L, "dbc_clean_query", l_clean_query);
  lua_register(L, "dbc_log", l_log);

  return;
}

// ===========================================================================
// Helper functions
// ===========================================================================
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
