#pragma once

#include "lua.h"
#include <lualib.h>
#include <stdbool.h>

#include <event2/http.h>
#include <hiredis.h>

// Forward declaration to avoid circular includes
typedef struct config          config_s;
typedef struct conf_web        conf_web_s;
typedef struct monitor         monitor_s;
typedef struct cache           cache_s;
typedef struct lua_web_session lua_web_session_s;

#define MAX_URL_PATH (4096)
#define BUFFER_INITIAL_SIZE (4096)

typedef struct web_lua {
        lua_State         *L;
        lua_web_session_s *session;
} web_lua_s;

typedef struct web {
        const conf_web_s *web_cfg;
        redisContext     *redis;
        web_lua_s        *lua;
} web_s;

web_s *web_new(const config_s *cfg);
void   web_free(web_s *web);
bool   web_request(web_s *web, const char *path, struct evhttp_request *req);
