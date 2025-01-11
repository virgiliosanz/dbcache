#include <core/dbg.h>
#include <core/memory.h>
#include <dc/application.h>

void app_run(dc_application_t *app) { debug("Running App"); }
void app_free(dc_application_t *app)
{
    redisFree(app->r);
    lua_close(app->l);
}

dc_application_t *app_create(const dc_config_t *cfg)
{
    struct timeval timeout = {cfg->redis->timeout, 0}; // 1.5 seconds

    redisContext *c =
        redisConnectWithTimeout(cfg->redis->host, cfg->redis->port, timeout);
    check(c != NULL,
          "Cannot connect to redis %s:%d",
          cfg->redis->host,
          cfg->redis->port);
    check(c->err == 0,
          "Error connecting to redis %s:%d: %s",
          cfg->redis->host,
          cfg->redis->port,
          c->errstr);

    lua_State *l = luaL_newstate();
    luaL_openlibs(l);

    dc_application_t *t = ALLOC_INIT(dc_application_t, {.r = c, .l = l});

    return t;

error:
    return NULL;
}
