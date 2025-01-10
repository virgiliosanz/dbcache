-- Configuración del programa
host = "127.0.0.1"
port = 9090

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
