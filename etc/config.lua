-- config.lua
config = {
  database = {
    host = "localhost",
    port = 3306,
    user = "root",
    -- password = "password",
  },
  server = {
    port = 8080,
    max_clients = 100,
  },
}

function call_c_function()
  local config_data = {
    name = "example",
    value = 42,
  }

  -- Call the C function
  local result_data = process_config(config_data)

  return result_data
end
