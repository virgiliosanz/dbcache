cache = require("etc/dbcache")

on_insert = function(query_info, session)
  -- Cache.log("Type: %d", query_info.type)
  -- Cache.log(string.format("Key: %s", query_info.key))
  -- Cache.log(string.format("Fingerprint: %s", query_info.fingerprint))
  -- Cache.log(string.format("Tables: %s", table.concat(query_info.tables, ", ")))
  -- Cache.log(string.format("Query: %s", query_info.query))
  -- Cache.log(string.format("Normalized: %s", query_info.normalized))
  -- Cache.log(string.format("session: %s", session))

  -- cache.log(
  --   string.format(
  --     "INSERT - deleting cache for tables: '%s' on query_key: %s fingerprint: %s query %70s...",
  --     table.concat(query_info.tables, ", "),
  --     query_info.key,
  --     query_info.fingerprint,
  --     query_info.query
  --   )
  -- )
  -- exceptions = ""
  -- if table == "mytable" the
  --    exceptions = "e0f40d61928334d6 1b6ad8ffecc28ee8"
  -- end
  --
  local exceptions = ""
  -- if query_info.fingerprint == "620954d86c959591" then
  --   cache.log("fingerprint: " .. query_info.fingerprint)
  --   exceptions = "ab7f863d584db2f1"
  -- end

  for _, v in pairs(query_info.tables) do
    cache.clean_queries_using_table(session, v, exceptions)
  end
end
