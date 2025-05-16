package.path = "./web/lua/?.lua;" .. package.path

local dbc = require("lib.dbc")
local routes = require("routes")

-- dbc.log(package.path)

index = function(req, method, path)
  dbc.http_add_header(req, "Pragma", "no-cache")
  local ok = routes:execute(method, path, { req = req })
  local response = false

  if ok then
    -- TODO: Esta cabecera debería de setearla el handler....
    dbc.http_add_header(req, "Content-Type", "text/html; charset=UTF-8")
    response = dbc.http_send(req, 200, "OK")
  else
    response = dbc.http_send(req, 404, "Not Found")
  end
  -- dbc.log(string.format("INDEX - reponse: %s", response))

  return response
end
