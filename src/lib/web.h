#pragma once

#include <stdbool.h>

#include <lauxlib.h>

// Forward declaration to avoid circular includes
typedef struct config          config_s;
typedef struct conf_web        conf_web_s;
typedef struct monitor         monitor_s;
typedef struct cache           cache_s;
typedef struct lua_web_session lua_web_session_s;
typedef struct redis           redis_s;
struct evhttp_request;

typedef struct web {
        const conf_web_s *web_cfg;
        redis_s          *r;

        lua_State         *L;
        lua_web_session_s *session;
} web_s;

web_s *web_new(const config_s *cfg);
void   web_free(web_s *web);
bool   web_request(web_s *web, const char *path, struct evhttp_request *req);
