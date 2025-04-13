#undef NDEBUG
#define DEBUG_HERE

#include <stdint.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <pg_query.h>

#include <core/dbg.h>
#include <core/minunit.h>

#include <dbcache/config.h>
#include <dbcache/lua.h>
#include <dbcache/query.h>

#include "config_tests.h"

static lua_State *L = 0;

static const char *CFG_FILE    = "etc/test/config.lua";
static const char *FUNC_FILE   = "etc/test/function.lua";
static const char *CFG_DB_FILE = "etc/test/test_db.lua";

char *test_load_config_file(void)
{
        int r;
        r = luaL_loadfile(L, CFG_FILE);
        mu_assert(r == LUA_OK, "Error loading file: %s", lua_tostring(L, -1));

        r = lua_pcall(L, 0, 0, 0);
        mu_assert(r == LUA_OK, "Error loading file: %s", lua_tostring(L, -1));

        return 0;
}

char *test_get_config(void)
{
        lua_getglobal(L, "config");

        // Get database configuration
        lua_getfield(L, -1, "database");
        lua_getfield(L, -1, "host");
        const char *db_host = lua_tostring(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, -1, "port");
        int db_port = lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, -1, "user");
        const char *db_user = lua_tostring(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, -1, "password");
        const char *db_password = lua_tostring(L, -1);
        lua_pop(L, 1);

        lua_pop(L, 1); // pop database table

        // Get server configuration
        lua_getfield(L, -1, "server");
        lua_getfield(L, -1, "port");
        int server_port = lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, -1, "max_clients");
        int max_clients = lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_pop(L, 1); // pop server table

        // Print configurations
        trace("Database Configuration:");
        trace("  Host: %s", db_host);
        trace("  Port: %d", db_port);
        trace("  User: %s", db_user);
        trace("  Password: %s", db_password);

        trace("Server Configuration:");
        trace("  Port: %d", server_port);
        trace("  Max Clients: %d", max_clients);

        return 0;
}

typedef struct {
        int         id;
        const char *name;
} MyStruct;

// Function to push a C struct to Lua
void pushMyStruct(lua_State *L, MyStruct *s)
{
        lua_newtable(L);
        lua_pushstring(L, "id");
        lua_pushinteger(L, s->id);
        lua_settable(L, -3);
        lua_pushstring(L, "name");
        lua_pushstring(L, s->name);
        lua_settable(L, -3);
}

// Function to get a C struct from Lua
MyStruct getMyStruct(lua_State *L, int index)
{
        MyStruct s;
        lua_pushstring(L, "id");
        lua_gettable(L, index);
        s.id = lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_pushstring(L, "name");
        lua_gettable(L, index);
        s.name = lua_tostring(L, -1);
        lua_pop(L, 1);
        return s;
}

// The exported C function that Lua will call
int processMyStruct(lua_State *L)
{
        MyStruct input = getMyStruct(L, 1);
        trace("Lua called processMyStruct with id: %d, name: %s", input.id,
              input.name);
        MyStruct output = { input.id + 1, "Processed" };
        pushMyStruct(L, &output);
        return 1; // Number of return values
}

char *test_run_lua_func(void)
{
        lua_register(L, "processMyStruct", processMyStruct);
        int s = luaL_dofile(L, FUNC_FILE);
        mu_assert(s == LUA_OK, "Error loading '%s': %s\n", FUNC_FILE,
                  lua_tostring(L, -1));

        // Prepare the input struct
        MyStruct input = { 1, "Test" };
        pushMyStruct(L, &input);

        // Call the Lua function
        lua_getglobal(L, "luaFunction");
        lua_pushvalue(L, -2); // Push the struct
        s = lua_pcall(L, 1, 1, 0);
        mu_assert(s == LUA_OK, "Failed to call luaFunction: %s\n",
                  lua_tostring(L, -1));

        // Get the result
        MyStruct result = getMyStruct(L, -2);
        trace("C received id: %d, name: %s", result.id, result.name);

        return 0;
}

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

void change_mtime(const char *filename)
{
        struct stat    foo;
        struct utimbuf new_times;
        int            r = 0;

        r = stat(filename, &foo);
        warn_if(r != 0, "Error stating: %s", filename);

        new_times.actime  = foo.st_atime; /* keep atime unchanged */
        new_times.modtime = time(NULL); /* set mtime to current time */

        r = utime(filename, &new_times);
        warn_if(r != 0, "Error calling utime: %s", filename);

        return;
}

char *test_callbacks(void)
{
        query_s        *qi;
        test_queries_s *test_query = test_queries;
        int             s          = 0;

        config_s *cfg = conf_load(CFG_DB_FILE);
        mu_assert(cfg, "Config is empty");

        lua_State *L = lua_new_state();
        mu_assert(L, "Cannot allocate lua state");
        lua_load_callbacks(L, cfg->callbacks);

        qi = query_alloc();
        mu_assert(qi, "Cannot allocate Query Info");

        while (test_query->query != 0) {
                query_parse(qi, test_query->query, NULL);
                conf_callback_s *cb = &cfg->callbacks[qi->type];
                trace("calling %s for type %d", cb->func_name, qi->type);
                lua_getglobal(L, cb->func_name);
                mu_assert(lua_isfunction(L, -1),
                          "'%s' is not a valid lua function", cb->func_name);
                push_query_info(L, qi);
                lua_pushlightuserdata(L, L);

                s = lua_pcall(L, 2, 0, 0);
                mu_assert(s == LUA_OK, "Error calling Lua function %s: %s\n",
                          cb->func_name, lua_tostring(L, -1));

                test_query++;
        }

        query_free(qi);

        trace("Run callbacks after reload");
        change_mtime("etc/test/on_insert.lua");
        change_mtime("etc/test/on_update.lua");
        /* sleep(1); */

        lua_reload_callbacks(L, cfg->callbacks);

        conf_free(cfg);
        lua_close(L);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        L = luaL_newstate();
        luaL_openlibs(L);

        mu_run_test(test_load_config_file);
        mu_run_test(test_get_config);
        mu_run_test(test_run_lua_func);
        mu_run_test(test_callbacks);

        lua_close(L);
        pg_query_exit();

        return NULL;
}

RUN_TESTS(all_tests)
