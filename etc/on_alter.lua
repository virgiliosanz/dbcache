cache = require("etc/dbcache")

on_alter = function(query_info, session)
  -- Cache.log("Type: %d", query_info.type)
  -- Cache.log(string.format("Key: %s", query_info.key))
  -- Cache.log(string.format("Fingerprint: %s", query_info.fingerprint))
  -- Cache.log(string.format("Tables: %s", table.concat(query_info.tables, ", ")))
  -- Cache.log(string.format("Query: %s", query_info.query))
  -- Cache.log(string.format("Normalized: %s", query_info.normalized))
  -- Cache.log(string.format("session: %s", session))

  -- In this case it may be worth analyze before deleting all the tables or
  -- only the queries/fingerprints tha are affected
  -- Cache.log(
  --   string.format(
  --     "ALTER - deleting cache for tables: '%s'  on query_key: %s fingerprint: %s",
  --     table.concat(query_info.tables, ", "),
  --     query_info.Key,
  --     query_info.fingerprint
  --   )
  -- )
  -- exceptions = ""
  -- if table == "mytable" the
  --    exceptions = "e0f40d61928334d6 1b6ad8ffecc28ee8"
  -- end
  --
  local exceptions = ""
  for _, v in pairs(query_info.tables) do
    cache.clean_queries_using_table(session, v, exceptions)
  end
end
