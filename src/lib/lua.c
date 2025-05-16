// #define DEBUG_HERE

#include <string.h>
#include <sys/stat.h>

#include <event2/buffer.h>
#include <event2/http.h>

#include "config.h"
#include "db.h"
#include "dbg.h"
#include "dstrings.h"
#include "generics.h"
#include "lua.h"
#include "memory.h"
#include "query.h"
#include "redis.h"
#include "web.h"

static const char *LUA_WEB_INDEX_FUNC = "index";

static void   _load_lua_callback(lua_State *L, conf_callback_s *cb);
static void   _lua_register_functions(lua_State *L);
static void   _push_query_info(lua_State *L, const query_s *qi);
static time_t _modified_time_for_file(const char *filename);

lua_State *lua_new_state(void)
{
        lua_State *L = luaL_newstate();
        error_if(L == NULL, error, DBC_ERR_NULL_PTR);

        luaL_openlibs(L);
        _lua_register_functions(L);

        return L;

error:
        lua_pop(L, 1);
        return NULL;
}

lua_db_session_s *lua_db_session_alloc(redis_s *r)
{
        lua_db_session_s *session = ALLOC_INIT(
                lua_db_session_s, { .r        = r,
                                    .qi       = query_alloc(),
                                    .stream   = ds_alloc(BEV_BUFFER_SIZE),
                                    .duration = 0 });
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
        if (!session) return;

        query_free(session->qi);
        ds_free(session->stream);

        ALLOC_FREE(session);
}

lua_web_session_s *lua_web_session_alloc(redis_s *r, struct evhttp_request *req)
{
        lua_web_session_s *sess = 0;
        error_if(!r, error, DBC_ERR_NULL_PTR);
        error_if(!req, error, DBC_ERR_NULL_PTR);

        sess = ALLOC_INIT(lua_web_session_s, { .r = r, .request = req });
        error_if(!sess, error, DBC_ERR_NOMEM);

        sess->headers = evhttp_request_get_output_headers(sess->request);
        error_if(!sess->headers, error, DBC_ERR_NOMEM);

        sess->buffer = evbuffer_new();
        error_if(!sess->buffer, error, DBC_ERR_NOMEM);

        return sess;

error:
        lua_web_session_free(sess);
        return 0;
}

void lua_web_session_free(lua_web_session_s *sess)
{
        if (!sess) return;
        if (sess->buffer) evbuffer_free(sess->buffer);
        if (sess->headers) evhttp_clear_headers(sess->headers);

        ALLOC_FREE(sess);
}

//
// Remmeber to make copies of query info and streams to lua_session_s to avoid
// race conditions. LUA scripts run in its own threat...
//
void lua_exec_callback(conf_callback_s *cb, db_s *db)
{
        lua_db_session_s *sess = 0;
        error_if(db == NULL, error, DBC_ERR_NULL_PTR);
        error_if(cb == NULL, error, DBC_ERR_NULL_PTR);

        sess = lua_db_session_alloc(db->r);
        error_if(!sess, error, DBC_ERR_NOMEM);

        query_dup(sess->qi, db->session.qi);
        ds_dup(sess->stream, db->session.server_data);

        sess->ip_addr = db->net.ip_addr;

        // Check the callback to call
        debug("Calling lua from %s for %s - (%s - %s): '%80s..'", sess->ip_addr;
              cb->func_name, sess->qi->fingerprint, sess->qi->key,
              sess->qi->query);

        lua_getglobal(db->lua.L, cb->func_name);
        error_if(lua_isfunction(db->lua.L, -1) == 0, error,
                 "'%s' is not a valid lua function", cb->func_name);

        _push_query_info(db->lua.L, sess->qi);

        lua_pushlightuserdata(db->lua.L, sess);

        // call lua!
        int s = lua_pcall(db->lua.L, 2, 0, 0);
        error_if(s != LUA_OK, error, "Error calling Lua function %s: %s\n",
                 cb->func_name, lua_tostring(db->lua.L, -1));

        lua_db_session_free(sess);
        return;

error:
        if (sess) lua_db_session_free(sess);
        lua_pop(db->lua.L, 1);
        return;
}

void lua_load_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N])
{
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                _load_lua_callback(L, &cbs[i]);
        }
}

void lua_reload_callbacks(lua_State *L, conf_callback_s cbs[QUERY_TYPES_N])
{
        time_t mtime = 0;

        info("Reload callbacks");
        for (size_t i = 0; i < QUERY_TYPES_N; i++) {
                if (!cbs[i].lua_file) continue;
                if (strlen(cbs[i].lua_file) == 0) continue;

                mtime = _modified_time_for_file(cbs[i].lua_file);
                if (cbs[i].last_modified < mtime) {
                        info("reloading '%s' timestamps differ %ld < %ld",
                             cbs[i].lua_file, cbs[i].last_modified, mtime);
                        _load_lua_callback(L, &cbs[i]);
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
        error_if(!web, error, DBC_ERR_NULL_PTR);
        error_if(!req, error, DBC_ERR_NULL_PTR);
        error_if(!path, error, DBC_ERR_NULL_PTR);
        error_if(!method, error, DBC_ERR_NULL_PTR);

        lua_getglobal(web->L, LUA_WEB_INDEX_FUNC);
        error_if(lua_isfunction(web->L, -1) == 0, error,
                 "'%s' is not a valid lua function", LUA_WEB_INDEX_FUNC);

        debug("calling lua for method: %s and path: %s", method, path);
        // call lua:
        // - 2 params sess and path
        // - 1 return value: true if everything went well false on other error

        lua_web_session_s *sess = lua_web_session_alloc(web->r, req);

        lua_pushlightuserdata(web->L, sess);
        lua_pushstring(web->L, method);
        lua_pushstring(web->L, path);

        int s = lua_pcall(web->L, 3, 1, 0);
        if (s != LUA_OK) {
                warn("Error calling Lua function %s: %s\n", LUA_WEB_INDEX_FUNC,
                     lua_tostring(web->L, -1));
                lua_pop(web->L, 1);
                goto error;
        }
        debug("After calling lua_pcall");

        bool ret = lua_isboolean(web->L, -1) ? lua_toboolean(web->L, -1) :
                                               false;
        lua_pop(web->L, 1);

        lua_web_session_free(sess);

        return ret;

error:
        return false;
}

// ===========================================================================
// Exported functions to lua scripts
// ===========================================================================
/**
* call in lua as:
*
* - cache.store_query(session, ttl)
*
*/
static int l_store_query(lua_State *L)
{
        lua_db_session_s *sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        size_t ttl = luaL_checkinteger(L, 2);

        debug("saving query to cache...");
        cache_store_query(sess->r, sess->qi, sess->stream, sess->duration, ttl);

        monitor_cached(sess->r, sess->qi->fingerprint);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

/**
* call in lua as:
*
* - cache.clean_queries_using_table(session, table_name)
*
*/
static int l_clean_for_table(lua_State *L)
{
        lua_db_session_s *sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        error_if(!luaL_checkstring(L, 2), error, "table name is not comming");
        const char *table = luaL_checkstring(L, 2);

        cache_clean_for_table(sess->r, table);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

/**
* call in lua as:
*
* - cache.clean_queries_of_type(session, query_type)
*
*/
static int l_clean_for_type(lua_State *L)
{
        lua_db_session_s *sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        cache_clean_for_fingerprint(sess->r, sess->qi);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

/**
* call in lua as:
*
* - cache.clean_query(session, query_id)
*
*/
static int l_clean_query(lua_State *L)
{
        lua_db_session_s *sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        cache_clean_query(sess->r, sess->qi);

        return 0;

error:
        return luaL_error(L, "error getting cache data");
}

/**
 * call in lua as:
 *
 * - cache.log(string.format("Key: %s", query_info.key))
 */
static int l_log(lua_State *L)
{
        fprintf(stderr, "[LUA] - %s\n", luaL_checkstring(L, 1));
        return 0;
}

/**
* call in lua as:
*
* - dbc.http_send(req, status, reason) ->
*			dbc.http_send(req, 200, "OK")
*/
static int l_http_send(lua_State *L)
{
        lua_web_session_s *sess = 0;

        error_if(L == NULL, error, DBC_ERR_NULL_PTR);

        sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        const int   status = lua_tointeger(L, 2);
        const char *reason = lua_tostring(L, 3);

        evhttp_send_reply(sess->request, status, reason, sess->buffer);

        lua_pushboolean(L, true);
        return 1;

error:
        lua_pushboolean(L, false);
        evhttp_send_reply(sess->request, 500, "Server error", sess->buffer);
        return 1;
}

/**
* call in lua as:
*
* - dbc.http_add_header(req, name, value) ->
*			dbc.http_add_header(body, "Content-Type", "text/html")
*/
static int l_http_add_header(lua_State *L)
{
        lua_web_session_s *sess = 0;

        error_if(L == NULL, error, DBC_ERR_NULL_PTR);

        sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        const char *name = lua_tostring(L, 2);
        error_if(!name, error, "header name is not comming");

        const char *value = lua_tostring(L, 3);
        error_if(!value, error, "header value is not comming");

        evhttp_add_header(sess->headers, name, value);

        lua_pushboolean(L, true);
        return 1; // numero de resultados

error:
        lua_pushboolean(L, false);
        return 1;
}

/**
* call in lua as:
*
* - dbc.http_add_header(req, body) ->
*			dbc.http_add_header(body, "<h1>Hello!!</h1>")
*/
static int l_http_set_body(lua_State *L)
{
        lua_web_session_s *sess = 0;

        error_if(L == NULL, error, DBC_ERR_NULL_PTR);

        sess = lua_touserdata(L, 1);
        error_if(sess == NULL, error, DBC_ERR_NULL_PTR);

        const char *body = luaL_checkstring(L, 2);
        error_if(!body, error, "body is not comming");

        debug("body: %s", body);

        evbuffer_add_printf(sess->buffer, "%s", body);

        // Response a boolean to the lua caller
        lua_pushboolean(L, true);
        return 1; // numero de resultados

error:
        lua_pushboolean(L, false);
        return 1;
}

static void _lua_register_functions(lua_State *L)
{
        // DB Cache exported functions
        lua_register(L, "dbc_store_query", l_store_query);
        lua_register(L, "dbc_clean_queries_in_table", l_clean_for_table);
        lua_register(L, "dbc_clean_queries_of_type", l_clean_for_type);
        lua_register(L, "dbc_clean_query", l_clean_query);
        lua_register(L, "dbc_log", l_log);

        // Web console exported functions
        lua_register(L, "dbc_http_send", l_http_send);
        lua_register(L, "dbc_http_add_header", l_http_add_header);
        lua_register(L, "dbc_http_set_body", l_http_set_body);

        return;
}

// ===========================================================================
// Helper functions
// ===========================================================================
static void _push_query_info(lua_State *L, const query_s *qi)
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

static time_t _modified_time_for_file(const char *filename)
{
        struct stat attr;
        if (stat(filename, &attr) == 0) {
                return attr.st_mtime;
        }
        return 0;
}

static void _load_lua_callback(lua_State *L, conf_callback_s *cb)
{
        // No callback file to be read....
        if (!cb->lua_file) return;
        if (strlen(cb->lua_file) == 0) return;

        int s = luaL_dofile(L, cb->lua_file);
        error_if(s != LUA_OK, error, "Error loading '%s': %s\n", cb->lua_file,
                 lua_tostring(L, -1));

        lua_getglobal(L, cb->func_name);
        error_if(!lua_isfunction(L, -1), error,
                 "'%s is not a valid Lua function in '%s'\n", cb->func_name,
                 cb->lua_file);

        cb->last_modified = _modified_time_for_file(cb->lua_file);

error:
        lua_pop(L, 1); // Remove function from stack
        return;
}
