#pragma once

#include <dbcache/config.h>
#include <lua.h>

void proxy_run(lua_State *L, const config_t *conf);
