-- Function to decode URL parameters
local function decodeParams(url)
  local params = {}
  for key, value in string.gmatch(url, "([^&=?]+)=([^&=?]+)") do
    params[key] = value
  end
  return params
end

-- Function to split a URL path into segments
local function splitPath(url)
  local pathSegments = {}
  for segment in string.gmatch(url, "([^/]+)") do
    table.insert(pathSegments, segment)
  end
  return pathSegments
end

-- Define some example route handling functions
local function home_handler(params)
  return {
    GET = function()
      return "Home Page (GET)"
    end,

    POST = function()
      return "Home Page (POST)"
    end,
  }
end

local function handleHomeGET(params)
  return "Home Page (GET)"
end

local function handleHomePOST(params)
  return "Home Page (POST)"
end

local function handleUserGET(params)
  return "User Page (GET), ID: " .. (params.id or "unknown")
end

local function handleUserPOST(params)
  return "User Page (POST), ID: " .. (params.id or "unknown")
end

local function handleNotFound(params)
  return "404 Not Found"
end

-- Route table with HTTP method
local routes = {
  ["test"] = home_handler(),
  ["home"] = {
    GET = handleHomeGET,
    POST = handleHomePOST,
  },
  ["user"] = {
    GET = handleUserGET,
    POST = handleUserPOST,
  },
}

-- Main router function
local function router(method, url)
  -- Split the URL into path and query string
  local path, queryString = string.match(url, "([^?]*)%??(.*)")
  local pathSegments = splitPath(path)

  -- Extract the first segment to determine the route
  local route = pathSegments[1]
  local methodHandlers = routes[route] or {}
  local handler = methodHandlers[method] or handleNotFound

  -- Decode query parameters
  local params = decodeParams(queryString)

  -- Call the appropriate handler
  return handler(params)
end

-- Example usage
local requests = {
  { method = "GET",  url = "/home" },
  { method = "POST", url = "/home" },
  { method = "GET",  url = "/user?id=123" },
  { method = "POST", url = "/user?id=123" },
  { method = "GET",  url = "/unknown" },
}

for _, request in ipairs(requests) do
  print(router(request.method, request.url))
end
