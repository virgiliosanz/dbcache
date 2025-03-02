Cache = require("etc/dbcache")

on_update = function(query_info, data)
  -- Cache.log("Type: %d", query_info.type)
  Cache.log(string.format("Key: %s", query_info.key))
  Cache.log(string.format("Fingerprint: %s", query_info.fingerprint))
  Cache.log(string.format("Tables: %s", table.concat(query_info.tables, ", ")))
  Cache.log(string.format("Query: %s", query_info.query))
  Cache.log(string.format("Normalized: %s", query_info.normalized))
  Cache.log(string.format("data: %s", data))

  for k, v in pairs(query_info.tables) do
    print("[LUA] on_update: ", v)
  end
end
