config = {
  database = {
    host = "127.0.0.1",
    port = 15210,
    username = "username",
    password = "password",
  },
  server = {
    port = 1521,
    max_clients = 1000,
  },
}

function call_c_function()
  print("[LUA] calling c function")
  process_config()
end
