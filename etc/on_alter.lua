Cache = require("etc/dbcache")

on_alter = function(query_info, data)
  -- Cache.log("Type: %d", query_info.type)
  -- Cache.log(string.format("Key: %s", query_info.key))
  -- Cache.log(string.format("Fingerprint: %s", query_info.fingerprint))
  -- Cache.log(string.format("Tables: %s", table.concat(query_info.tables, ", ")))
  -- Cache.log(string.format("Query: %s", query_info.query))
  -- Cache.log(string.format("Normalized: %s", query_info.normalized))
  -- Cache.log(string.format("data: %s", data))

  -- In this case it may be worth analyze before deleting all the tables or
  -- only the queries/fingerprints tha are affected
  for _, v in pairs(query_info.tables) do
    Cache.log(string.format("deleting table: %s", v))
    Cache.clean_queries_using_table(data, v)
    Cache.log(string.format("table: %s deleted!", v))
  end

  Cache.store_query(data, Cache.default_ttl)
end
