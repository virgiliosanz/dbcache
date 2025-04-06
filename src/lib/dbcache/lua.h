#pragma once

#include <event2/http.h>
#include <lualib.h>

#include <dbcache/config.h>

// Forward struct definition to avoid circular inclusion
typedef struct db  db_s;
typedef struct web web_s;

/**
 * execute a the callback for db
 */
void lua_exec_callback(conf_callback_s *cb, db_s *db);

/**
 * Create new state for a new connection. It loads the callbacks and register
 * the exported functions
 */
lua_State *lua_new_state(void);

void lua_load_callbacks(lua_State *L, conf_callback_s cb[QUERY_TYPES_N]);
/**
 * Reload the callbacks, useful when we allow to change then life
 * Be carefull when going to implemented it, as it callback has to have its own
 * file modified time... Otherwise only just one callback would be realoaded
 */
void lua_reload_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N]);

// Functions to be used inthe web interface
void lua_load_webentry(lua_State *L, const char *lua_script);
bool lua_http_request(web_s                 *web,
                      struct evhttp_request *req,
                      const char            *method,
                      const char            *path);
