#include <core/minunit.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int         id;
    const char *name;
    double      value;
} MyStruct;

// Crear un estado de Lua
lua_State *LUA_STATE;

// Función para cargar un valor entero desde el archivo de configuración Lua
int get_lua_config_int(lua_State *L, const char *key, int default_value)
{
    lua_getglobal(L, key);
    if (!lua_isinteger(L, -1)) {
        lua_pop(L, 1);        // Sacar el valor inválido del stack
        return default_value; // Retornar valor por defecto
    }
    int value = lua_tointeger(L, -1);
    lua_pop(L, 1); // Sacar el valor válido del stack
    return value;
}

// Función para cargar un valor string desde el archivo de configuración Lua
const char *
get_lua_config_string(lua_State *L, const char *key, const char *default_value)
{
    lua_getglobal(L, key);
    if (!lua_isstring(L, -1)) {
        lua_pop(L, 1);        // Sacar el valor inválido del stack
        return default_value; // Retornar valor por defecto
    }
    const char *value = lua_tostring(L, -1);
    lua_pop(L, 1); // Sacar el valor válido del stack
    return value;
}

void call_lua_callback(lua_State *L, const char *func_name, int arg)
{
    lua_getglobal(L, func_name);

    check(lua_isfunction(L, -1), "'%s' is not a lua function", func_name);

    // Pasar un argumento desde C a Lua
    lua_pushinteger(L, arg);

    // Llamar a la función con 1 argumento y esperar 1 resultado
    int r = lua_pcall(L, 1, 1, 0);
    check(r == LUA_OK, "Error running %s: %s", func_name, lua_tostring(L, -1));

    r = lua_isinteger(L, -1);
    check(r, "The result from '%s' is not an integer", func_name);

    int result = lua_tointeger(L, -1);
    debug("Result value %d", result);
    return;

error:
    // Sacar el resultado del stack
    lua_pop(L, 1);
}

void push_c_struct_to_lua(lua_State *L, MyStruct *input)
{
    lua_newtable(L); // Crear una nueva tabla en la pila

    // Agregar los campos a la tabla
    lua_pushstring(L, "id");
    lua_pushinteger(L, input->id);
    lua_settable(L, -3); // tabla["id"] = input->id

    lua_pushstring(L, "name");
    lua_pushstring(L, input->name);
    lua_settable(L, -3); // tabla["name"] = input->name

    lua_pushstring(L, "value");
    lua_pushnumber(L, input->value);
    lua_settable(L, -3); // tabla["value"] = input->value
}

// Función para leer una estructura desde una tabla de Lua
MyStruct get_c_struct_from_lua(lua_State *L)
{
    MyStruct result;

    lua_getfield(L, -1, "id");
    result.id = luaL_checkinteger(L, -1);
    lua_pop(L, 1); // Sacar el valor de la pila

    lua_getfield(L, -1, "name");
    result.name = luaL_checkstring(L, -1);
    lua_pop(L, 1); // Sacar el valor de la pila

    lua_getfield(L, -1, "value");
    result.value = luaL_checknumber(L, -1);
    lua_pop(L, 1); // Sacar el valor de la pila

    return result;
}

// Función para llamar al callback Lua con una estructura de entrada y recibir
// una estructura de salida
MyStruct call_lua_callback_with_struct(lua_State  *L,
                                       const char *func_name,
                                       MyStruct   *input)
{
    // Obtener la función del stack global
    lua_getglobal(L, func_name);
    check(lua_isfunction(L, -1), "'%s' is not a lua function", func_name);

    // Pasar la estructura como tabla a Lua
    push_c_struct_to_lua(L, input);

    // Llamar a la función con 1 argumento y esperar 1 resultado
    int r = lua_pcall(L, 1, 1, 0);
    check(r == LUA_OK, "Error running %s: %s", func_name, lua_tostring(L, -1));

    // Leer la estructura de salida desde la tabla devuelta por Lua
    MyStruct output = get_c_struct_from_lua(L);

    // Sacar la tabla del stack
    lua_pop(L, 1);

    return output;

error:
    lua_pop(L, 1);
    return (MyStruct){0, "error", 0.0}; // Retornar estructura por defecto
}

char *test_readinit(void)
{
    // Archivo de configuración Lua
    const char *config_file = "etc/init.lua";

    // Cargar y ejecutar el archivo de configuración
    int r = luaL_dofile(LUA_STATE, config_file);
    mu_assert(LUA_OK == r,
              "Error loading '%s': %s",
              config_file,
              lua_tostring(LUA_STATE, -1));
    return 0;
}

char *test_getconf(void)
{
    // Leer valores básicos de configuración
    const char *host = get_lua_config_string(LUA_STATE, "host", "localhost");
    int         port = get_lua_config_int(LUA_STATE, "port", 8080);

    debug("Configuraciones cargadas:");
    debug("Host: %s", host);
    debug("Port: %d", port);

    return 0;
}

char *test_callback(void)
{
    call_lua_callback(LUA_STATE, "on_data_received", 42);

    return 0;
}

char *test_callbackwithstruct(void)
{
    MyStruct input = {1, "InputStruct", 123.45};

    MyStruct output =
        call_lua_callback_with_struct(LUA_STATE, "process_struct", &input);
    mu_assert(output.id != 0, "Id should not be 0");
    mu_assert(strcmp(output.name, "error") != 0, "name should not be 'error'");
    mu_assert(output.value != 0.0, "Value should not be 0.0");

    debug("Estructura devuelta por Lua:");
    debug("ID: %d", output.id);
    debug("Name: %s", output.name);
    debug("Value: %.2f", output.value);

    return 0;
}

char *all_tests(void)
{
    mu_suite_start();

    LUA_STATE = luaL_newstate();
    luaL_openlibs(LUA_STATE);

    mu_run_test(test_readinit);
    mu_run_test(test_getconf);
    mu_run_test(test_callback);
    mu_run_test(test_callbackwithstruct);

    lua_close(LUA_STATE);
    return NULL;
}

RUN_TESTS(all_tests)
