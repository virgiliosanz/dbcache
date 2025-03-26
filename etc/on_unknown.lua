Cache = require("etc/dbcache")

on_unknown = function(query_info, session)
  -- -- Cache.log("Type: %s", tostring(query_info.type))
  -- Cache.log("Key: %s", query_info.key)
  -- Cache.log("Fingerprint: %s", query_info.fingerprint)
  -- Cache.log("Tables: %s", table.concat(query_info.tables, ", "))
  -- Cache.log("Query: %s", query_info.query)
  -- Cache.log("Normalized: %s", query_info.normalized)
  -- Cache.log("session: %s", session)

  Cache.log("on unknown")
end
