Cache = require("etc/dbcache")

on_create = function(query_info, session)
  -- Cache.log("Type: %d", query_info.type)
  -- Cache.log(string.format("Key: %s", query_info.key))
  -- Cache.log(string.format("Fingerprint: %s", query_info.fingerprint))
  -- Cache.log(string.format("Tables: %s", table.concat(query_info.tables, ", ")))
  -- Cache.log(string.format("Query: %s", query_info.query))
  -- Cache.log(string.format("Normalized: %s", query_info.normalized))
  -- Cache.log(string.format("session: %s", session))
end
