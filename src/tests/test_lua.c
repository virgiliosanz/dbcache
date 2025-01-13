#include <core/dbg.h>
#include <core/minunit.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

static lua_State  *L        = 0;
const static char *CFG_FILE = "etc/config.lua";

typedef struct {
    const char *name;
    int         value;
} ConfigData;

typedef struct {
    const char *status;
    int         result;
} ReturnData;

ReturnData process_config(ConfigData config)
{
    ReturnData ret;
    ret.status = "Processed";
    ret.result = config.value * 2; // Simulate some processing
    return ret;
}

// Exported function for Lua
int l_process_config(lua_State *L)
{
    ConfigData config;
    ReturnData ret;

    // Get the table from the top of the stack
    lua_pushstring(L, "name");
    lua_gettable(L, -2);
    config.name = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_pushstring(L, "value");
    lua_gettable(L, -2);
    config.value = lua_tointeger(L, -1);
    lua_pop(L, 1);

    ret = process_config(config);

    // Return a table with the ReturnData
    lua_newtable(L);
    lua_pushstring(L, "status");
    lua_pushstring(L, ret.status);
    lua_settable(L, -3);

    lua_pushstring(L, "result");
    lua_pushinteger(L, ret.result);
    lua_settable(L, -3);

    return 1; // Number of return values
}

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
    debug("Database Configuration:");
    debug("  Host: %s", db_host);
    debug("  Port: %d", db_port);
    debug("  User: %s", db_user);
    debug("  Password: %s", db_password);

    debug("Server Configuration:");
    debug("  Port: %d", server_port);
    debug("  Max Clients: %d", max_clients);

    return 0;
}

char *test_run_lua_func(void)
{
    /* Llamamos a la función de lua que llama a una funcion de C */
    lua_getglobal(L, "call_c_function");
    int r = lua_pcall(L, 0, 1, 0);
    mu_assert(r == LUA_OK, "Error running function: %s", lua_tostring(L, -1));

    // Assuming the returned value is a table
    mu_assert(lua_istable(L, -1), "expected a table as return value");

    // Get 'status' from the returned table
    lua_pushstring(L, "status");
    lua_gettable(L, -2);
    const char *status = lua_tostring(L, -1);
    lua_pop(L, 1);

    // Get 'result' from the returned table
    lua_pushstring(L, "result");
    lua_gettable(L, -2);
    int result = lua_tointeger(L, -1);
    lua_pop(L, 1);

    // Print the returned data
    debug("Return Data from Lua:");
    debug("  Status: %s", status);
    debug("  Result: %d", result);

    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    L = luaL_newstate();
    luaL_openlibs(L);
    lua_register(L, "process_config", l_process_config);

    mu_run_test(test_load_config_file);
    mu_run_test(test_get_config);
    mu_run_test(test_run_lua_func);

    lua_close(L);

    return NULL;
}

RUN_TESTS(all_tests)
