-- Configuración del programa
config = {
  redis = {
    host = "127.0.0.1",
    port = 6379,
    -- username = "",
    -- password = "",
    timeout = 2,
  },

  proxy = {
    -- listen_addr = ""
    listen_port = 15210,
    remote_host = "127.0.0.1",
    remote_port = 1521,
    read_timeout = 5,
    write_timeout = 5,

    db_name = "oracle",
    db_version = "21",
  },
}

local function on_select(data)
  return data
end

local function on_insert(data)
  return data
end

local function on_update(data)
  return data
end

local function on_create(data)
  return data
end

local function on_alter(data)
  return data
end

local function on_procedure(data)
  return data
end

-- Definición de una función callback
function on_data_received(data)
  print("[LUA] Lua recibió el dato:", data)
  return data * 2
end

-- Callback para procesar estructuras
function process_struct(input)
  print("[LUA] Lua recibió la estructura:")
  print("[LUA] ID:", input.id)
  print("[LUA] Name:", input.name)
  print("[LUA] Value:", input.value)

  -- Crear una nueva estructura de salida
  local output = {
    id = input.id + 1,
    name = "Processed_" .. input.name,
    value = input.value * 2,
  }

  return output
end
