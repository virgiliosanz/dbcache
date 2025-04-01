#pragma once

#include <lualib.h>

#include <dbcache/config.h>
#include <dbcache/db.h>
#include <dbcache/query.h>

/**
 * execute a the callback for db
 */
void lua_exec_callback(const conf_callback_s *cb, db_s *db);

/**
 * Create new state for a new connection. It loads the callbacks and register
 * the exported functions
 */
lua_State *lua_new_state(conf_callback_s cbs[QUERY_TYPES_N]);

/**
 * Reload the callbacks, useful when we allow to change then life
 * Be carefull when going to implemented it, as it callback has to have its own
 * file modified time... Otherwise only just one callback would be realoaded
 */
void lua_reload_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N]);
