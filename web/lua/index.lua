local cache = require("etc/dbcache")

index = function(req, method, path)
  cache.log(string.format("INDEX - method: %s path: %s", method, path))

  local headers = { ["Content-Type"] = "text/html; charset=UTF-8", ["Pragma"] = "no-cache" }
  local body = "Hello from lua 2"
  local response = cache.send_http_response(req, headers, body)
  cache.log(string.format("INDEX - reponse: %s", response))

  return response
end

-- Certainly! Here's an example of how you might use Lua to route requests to different functions based on the URL path:
-- ```lua
local routes = {
  ["/users"] = user_controller.get_all,
  ["/users/:id"] = user_controller.get_by_id,
  ["/users/:id/posts"] = user_controller.get_user_posts,
  -- ...
}

local function route(path)
  local handler = routes[path]
  if handler then
    return handler()
  else
    return "Not found"
  end
end
return route

-- ```
-- In this example, we've defined a `routes` table that maps URL paths to Lua functions. When a request comes in with a given path, the `route` function will look up the appropriate handler function in the `routes` table and return its result. If no matching handler is found, it returns "Not found".
--
-- You can then call the `route` function from your application's main entry point to handle incoming requests:
-- ```lua
local app = require("app")
local routes = require("routes")

app.use(function(req, res)
  local path = req.url.pathname
  local handler = routes[path]
  if handler then
    return handler()
  else
    return "Not found"
  end
end)
-- ```
-- This code will handle all incoming requests and route them to the appropriate handler function based on their URL path. You can customize this approach to fit your specific needs, such as adding additional middleware functions or using different routing mechanisms.
