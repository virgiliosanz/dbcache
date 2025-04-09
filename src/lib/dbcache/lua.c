#include "generics.h"
#include <string.h>
#include <sys/stat.h>

#include <event2/buffer.h>
#include <event2/http.h>
#include <lauxlib.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/cache.h>
#include <dbcache/config.h>
#include <dbcache/db.h>
#include <dbcache/lua.h>
#include <dbcache/monitor.h>
#include <dbcache/query.h>
#include <dbcache/web.h>

static const char *LUA_WEB_INDEX_FUNC = "index";

static void load_lua_callback(lua_State *L, conf_callback_s *cb);
static void lua_register_functions(lua_State *L);
static void push_query_info(lua_State *L, const query_s *qi);
static time_t modified_time_for_file(const char *filename);

lua_State *lua_new_state(void)
{
        lua_State *L = luaL_newstate();
        error_if(L == NULL, error, DBC_ERR_NULL_PTR);

        luaL_openlibs(L);
        lua_register_functions(L);

        return L;

error:
        lua_pop(L, 1);
        return NULL;
}

lua_db_session_s *lua_db_session_alloc(cache_s *cache, monitor_s *monitor)
{
        lua_db_session_s *session =
            ALLOC_INIT(lua_db_session_s, {.cache = cache,
                                          .mon = monitor,
                                          .qi = query_alloc(),
                                          .stream = ds_alloc(BEV_BUFFER_SIZE),
                                          .duration = 0});
        error_if(!session, error, DBC_ERR_NOMEM);
        error_if(!session->qi, error, DBC_ERR_NOMEM);
        error_if(!session->stream, error, DBC_ERR_NOMEM);

        return session;

error:
        lua_db_session_free(session);
        return 0;
}
void lua_db_session_free(lua_db_session_s *session)
{
        if (!session)
                return;

        query_free(session->qi);
        ds_free(session->stream);

        ALLOC_FREE(session);
}

lua_web_session_s *lua_web_session_alloc(cache_s *cache, monitor_s *monitor)
{
        lua_web_session_s *session =
            ALLOC_INIT(lua_web_session_s, {.cache = cache, .mon = monitor});
        error_if(!session, error, DBC_ERR_NOMEM);

        return session;
error:
        return 0;
}

void lua_web_session_free(lua_web_session_s *session)
{
        if (!session)
                return;
        ALLOC_FREE(session);
}

//
// Remmeber to make copies of query info and streams to lua_session_s to avoid
// race conditions. LUA scripts run in its own threat...
//
void lua_exec_callback(conf_callback_s *cb, db_s *db)
{
        error_if(db == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cb == NULL, error, DBC_ERR_NULL_PTR);

        lua_db_session_s *ls = db->lua.session;

        query_dup(ls->qi, db->session.qi);
        ds_dup(ls->stream, db->session.server_data);

        // Check the callback to call
        trace("Calling lua for %s - (%s - %s): '%80s..'", cb->func_name,
              ls->qi->fingerprint, ls->qi->key, ls->qi->query);

        lua_getglobal(db->lua.L, cb->func_name);
        error_if(lua_isfunction(db->lua.L, -1) == 0, error,
                 "'%s' is not a valid lua function", cb->func_name);
        push_query_info(db->lua.L, ls->qi);

        lua_pushlightuserdata(db->lua.L, ls);

        // call lua!
        int s = lua_pcall(db->lua.L, 2, 0, 0);
        debug("After lua call....");
        error_if(s != LUA_OK, error, "Error calling Lua function %s: %s\n",
                 cb->func_name, lua_tostring(db->lua.L, -1));

        return;

error:
        lua_pop(db->lua.L, 1);
        return;
}

void lua_load_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N])
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                load_lua_callback(L, &cbs[i]);
        }
}

void lua_reload_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N])
{
        time_t mtime = 0;

        info("Reload callbacks");
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                if (!cbs[i].lua_file)
                        continue;
                if (strlen(cbs[i].lua_file) == 0)
                        continue;

                mtime = modified_time_for_file(cbs[i].lua_file);
                if (cbs[i].last_modified < mtime) {
                        info("reloading '%s' timestamps differ %ld < %ld",
                             cbs[i].lua_file, cbs[i].last_modified, mtime);
                        load_lua_callback(L, &cbs[i]);
                }
        }
}

void lua_load_webentry(lua_State *L, const char *lua_script)
{
        error_if(NULL == L, noparams, DBC_ERR_NULL_PTR);
        error_if(NULL == lua_script, noparams, DBC_ERR_NULL_PTR);

        int s = luaL_dofile(L, lua_script);
        error_if(s != LUA_OK, error, "Error loading '%s': %s\n", lua_script,
                 lua_tostring(L, -1));

        lua_getglobal(L, LUA_WEB_INDEX_FUNC);
        error_if(!lua_isfunction(L, -1), error,
                 "'%s is not a valid Lua function in '%s'\n",
                 LUA_WEB_INDEX_FUNC, lua_script);

error:
        lua_pop(L, 1); // Remove function from stack
        return;

noparams:
        return;
}

bool lua_http_request(web_s *web, struct evhttp_request *req,
                      const char *method, const char *path)
{
        error_if(NULL == web, error, DBC_ERR_NULL_PTR);
        error_if(NULL == req, error, DBC_ERR_NULL_PTR);
        error_if(NULL == path, error, DBC_ERR_NULL_PTR);
        error_if(NULL == method, error, DBC_ERR_NULL_PTR);

        lua_State *L = web->lua->L;
        lua_getglobal(L, LUA_WEB_INDEX_FUNC);
        error_if(lua_isfunction(L, -1) == 0, error,
                 "'%s' is not a valid lua function", LUA_WEB_INDEX_FUNC);

        trace("calling lua for method: %s and path: %s", method, path);
        // call lua:
        // - 2 params sess and path
        // - 1 return value: true if everything went well false on other error
        lua_web_session_s *sess = web->lua->session;
        sess->req = req;

        lua_pushlightuserdata(L, &sess);
        lua_pushstring(L, method);
        lua_pushstring(L, path);

        int s = lua_pcall(L, 3, 1, 0);
        if (s != LUA_OK) {
                warn("Error calling Lua function %s: %s\n", LUA_WEB_INDEX_FUNC,
                     lua_tostring(L, -1));
                lua_pop(L, 1);
                goto error;
        }
        trace("After calling lua_pcall");

        bool ret = lua_isboolean(L, -1) ? lua_toboolean(L, -1) : false;
        lua_pop(L, 1);

        return ret;

error:
        return false;
}

// ===========================================================================
// Exported functions to lua scripts
// ===========================================================================
static int l_store_query(lua_State *L)
{
        lua_db_session_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, DBC_ERR_NULL_PTR);

        size_t ttl = luaL_checkinteger(L, 2);

        cache_store_query(cdata->cache, cdata->qi, cdata->stream,
                          cdata->duration, ttl);

        monitor_cached(cdata->mon, cdata->qi);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_for_table(lua_State *L)
{
        lua_db_session_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, DBC_ERR_NULL_PTR);

        error_if(!luaL_checkstring(L, 2), error, "table name is not comming");
        const char *table = luaL_checkstring(L, 2);

        cache_clean_for_table(cdata->cache, table);
        monitor_cleaned_by(cdata->mon, "table", table);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_for_type(lua_State *L)
{
        lua_db_session_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, DBC_ERR_NULL_PTR);

        cache_clean_for_fingerprint(cdata->cache, cdata->qi->fingerprint);
        monitor_cleaned_by(cdata->mon, "fingerprint", cdata->qi->fingerprint);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_clean_query(lua_State *L)
{
        lua_db_session_s *cdata = lua_touserdata(L, 1);
        error_if(cdata == NULL, error, DBC_ERR_NULL_PTR);

        cache_clean_query(cdata->cache, cdata->qi);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

static int l_log(lua_State *L)
{
        fprintf(stderr, "[LUA] %s - %s\n", dbg_time(), luaL_checkstring(L, 1));
        return 0;
}

static int l_send_http_response(lua_State *L)
{
        lua_web_session_s *sess = 0;
        struct evbuffer *evb = 0;
        error_if(!L, error, DBC_ERR_NULL_PTR);

        sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        // Tabla con las cabeceras
        error_if(!lua_istable(L, 2), error,
                 "No headers. (Content-Type at least)");

        // Load headers LUA table
        lua_pushnil(L); // first key
        struct evkeyvalq *headers =
            evhttp_request_get_output_headers(sess->req);
        while (lua_next(L, 2) != 0) {
                // Key in -2, value in -1
                const char *header = lua_tostring(L, -2);
                const char *value = lua_tostring(L, -1);
                evhttp_add_header(headers, header, value);

                trace("Header: %s, value: %s", header, value);
                lua_pop(L,
                        1); // Eliminar el valor, dejar la clave para lua_next
        }

        const char *body = luaL_checkstring(L, 3);
        error_if(!body, error, "body is not comming");
        trace("body: %s", body);

        evb = evbuffer_new();
        evbuffer_add_printf(evb, "%s", body);

        evhttp_send_reply(sess->req, 200, "OK", evb);
        evbuffer_free(evb);

        // Response a boolean to the lua caller
        lua_pushboolean(L, true);
        return 1; // numero de resultados

error:
        if (evb)
                evbuffer_free(evb);

        lua_pushboolean(L, false);
        return 1;
}

static void lua_register_functions(lua_State *L)
{
        lua_register(L, "dbc_store_query", l_store_query);
        lua_register(L, "dbc_clean_queries_in_table", l_clean_for_table);
        lua_register(L, "dbc_clean_queries_of_type", l_clean_for_type);
        lua_register(L, "dbc_clean_query", l_clean_query);
        lua_register(L, "dbc_log", l_log);
        lua_register(L, "dbc_send_http_response", l_send_http_response);

        return;
}

// ===========================================================================
// Helper functions
// ===========================================================================
static void push_query_info(lua_State *L, const query_s *qi)
{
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
        for (ssize_t i = 0; i < dsa_len(qi->tables); ++i) {
                lua_pushstring(L, dsa_string_get(qi->tables, i));
                lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "tables");
}

static time_t modified_time_for_file(const char *filename)
{
        struct stat attr;
        if (stat(filename, &attr) == 0) {
                return attr.st_mtime;
        }
        return 0;
}

static void load_lua_callback(lua_State *L, conf_callback_s *cb)
{
        // No callback file to be read....
        if (!cb->lua_file)
                return;
        if (strlen(cb->lua_file) == 0)
                return;

        int s = luaL_dofile(L, cb->lua_file);
        error_if(s != LUA_OK, error, "Error loading '%s': %s\n", cb->lua_file,
                 lua_tostring(L, -1));

        lua_getglobal(L, cb->func_name);
        error_if(!lua_isfunction(L, -1), error,
                 "'%s is not a valid Lua function in '%s'\n", cb->func_name,
                 cb->lua_file);

        cb->last_modified = modified_time_for_file(cb->lua_file);

error:
        lua_pop(L, 1); // Remove function from stack
        return;
}
