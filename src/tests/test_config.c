#undef NDEBUG

#include <pg_query.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <utime.h>

#include <core/minunit.h>

#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <dbcache/query.h>

#include "config_tests.h"

char *lua_file = "etc/test/test_db.lua";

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

char *test_callbacks(void) {
  query_s *qi;
  test_queries_s *test_query = test_queries;
  int s = 0;

  config_s *cfg = conf_load(lua_file);
  mu_assert(cfg, "Config is empty");

  lua_State *L = cfg->lua;

  qi = query_info_alloc();
  mu_assert(qi, "Cannot allocate Query Info");

  while (test_query->query != 0) {
    query_parse(qi, test_query->query, NULL);
    conf_callback_s *cb = &cfg->callbacks[qi->type];
    trace("calling %s for type %d", cb->func_name, qi->type);
    lua_getglobal(L, cb->func_name);
    mu_assert(lua_isfunction(L, -1), "'%s' is not a valid lua function",
              cb->func_name);
    push_query_info(L, qi);
    lua_pushlightuserdata(L, L);

    s = lua_pcall(L, 2, 0, 0);
    mu_assert(s == LUA_OK, "Error calling Lua function %s: %s\n", cb->func_name,
              lua_tostring(L, -1));

    test_query++;
  }

  query_info_free(qi);

  conf_free(cfg);

  return 0;
}

static char *test_config(void) {
  config_s *cfg = conf_load(lua_file);
  mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);
  config_to_log(cfg);
  conf_free(cfg);

  return 0;
}

void change_mtime(const char *filename) {
  struct stat foo;
  struct utimbuf new_times;
  int r = 0;

  r = stat(filename, &foo);
  warn_if(r >= 0, "Error stating: %s", filename);

  new_times.actime = foo.st_atime; /* keep atime unchanged */
  new_times.modtime = time(NULL);  /* set mtime to current time */

  r = utime(filename, &new_times);
  warn_if(r >= 0, "Error calling utime: %s", filename);

  return;
}

char *test_reload_scripts(void) {
  char *ret = 0;

  const char *lua_file = "etc/test/test_db.lua";

  config_s *cfg = conf_load(lua_file);
  mu_assert(cfg, "Error loading lua_file: '%s'", lua_file);

  ret = test_callbacks();
  mu_assert(!ret, "%s", ret);

  trace("Run callbacks after reload");
  change_mtime("etc/on_insert.lua");
  change_mtime("etc/on_update.lua");
  conf_reload_callbacks(cfg);
  ret = test_callbacks();
  mu_assert(!ret, "%s", ret);

  conf_free(cfg);
  return 0;
}

char *all_tests(void) {
  mu_suite_start();

  mu_run_test(test_config);
  mu_run_test(test_callbacks);
  mu_run_test(test_reload_scripts);
  pg_query_exit();
  return NULL;
}

RUN_TESTS(all_tests)
