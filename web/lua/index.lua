Cache = require("etc/dbcache")

index = function(req, method, path)
  Cache.log(string.format("INDEX - method: %s path: %s", method, path))

  local headers = { ["Content-Type"] = "text/html; charset=UTF-8", ["Pragma"] = "no-cache" }
  local body = "Hello from lua"
  local response = Cache.send_http_response(req, headers, body)
  Cache.log(string.format("INDEX - reponse: %s", response))

  return response
end
