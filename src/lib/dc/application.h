#pragma once
#include <dc/config.h>
#include <hiredis.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

typedef struct dc_application_s {
    redisContext *r;
    lua_State    *l;

} dc_application_t;

void              app_run(dc_application_t *app);
void              app_free(dc_application_t *app);
dc_application_t *app_create(const dc_config_t *cfg);
