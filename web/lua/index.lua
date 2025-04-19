local dbc = require("web.lua.lib.dbc")

index = function(req, method, path)
  dbc.log(string.format("INDEX - method: %s path: %s", method, path))

  local headers = { ["Content-Type"] = "text/html; charset=UTF-8", ["Pragma"] = "no-cache" }
  local body = "Hello from lua 2"
  local response = dbc.send_http_response(req, headers, body)
  dbc.log(string.format("INDEX - reponse: %s", response))

  return response
end
