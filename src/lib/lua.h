#pragma once

#include <stdbool.h>

#include <event2/http.h>
#include <lualib.h>

#include "generics.h"

#include "config.h"

// Forward struct definition to avoid circular inclusion
typedef struct db             db_s;
typedef struct web            web_s;
typedef struct query          query_s;
typedef struct dynamic_string dynamic_string_s;
typedef struct redis_async    redis_async_s;
typedef struct redis_sync     redis_sync_s;

typedef struct lua_db_session {
        redis_async_s    *r;
        query_s          *qi;
        dynamic_string_s *stream;
        double            duration;
        char             *ip_addr;
} lua_db_session_s;

typedef struct lua_web_session {
        redis_sync_s   *r;
        const config_s *cfg;

        struct evhttp_request *request;
        struct evkeyvalq      *headers;
        struct evbuffer       *buffer;
        int                    http_status_code;
} lua_web_session_s;

/**
 * execute a the callback for db
 */
void lua_exec_callback(conf_callback_s *cb, db_s *db);

/**
 * Create new state for a new connection. It loads the callbacks and register
 * the exported functions
 */
lua_State *lua_new_state(void);

lua_db_session_s *lua_db_session_alloc(redis_async_s *r);
void              lua_db_session_free(lua_db_session_s *session);

lua_web_session_s *lua_web_session_alloc(redis_sync_s *r, const config_s *cfg,
                                         struct evhttp_request *req);
void               lua_web_session_free(lua_web_session_s *sess);

void lua_load_callbacks(lua_State *L, conf_callback_s cb[QUERY_TYPES_N]);
/**
 * Reload the callbacks, useful when we allow to change then life
 * Be carefull when going to implemented it, as it callback has to have its own
 * file modified time... Otherwise only just one callback would be realoaded
 */
void lua_reload_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N]);

// Functions to be used inthe web interface
void lua_load_webentry(lua_State *L, const char *lua_script);
bool lua_http_request(web_s *web, struct evhttp_request *req,
                      const char *method, const char *path);
