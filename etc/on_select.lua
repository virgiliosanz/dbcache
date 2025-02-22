on_select = function(query_info, data)
  print("[LUA] on_select")
  print("\tType: ", query_info.type)
  print("\tKey: ", query_info.key)
  print("\tFingerprint: ", query_info.fingerprint)
  print("\tTables: ", table.concat(query_info.tables, ", "))
  print("\tQuery: ", query_info.query)
  print("\tNormalized: ", query_info.normalized)

  print("\tdata: ", data)

  local pg_tables = "location pg_class pg_namespace pg_type"
  local cache_it = true

  -- check if table list is empty
  if next(query_info.tables) == nil then
    -- print("[LUA] table list is empty: ")
    cache_it = false
  else
    for _, t in ipairs(query_info.tables) do
      -- print("[LUA] table: ", t)
      if string.find(pg_tables, t) then
        -- print("[LUA] cache false: ")
        cache_it = false
        break
      end
    end
  end

  print("\tcache_it: ", cache_it, " tables: ", table.concat(query_info.tables, ", "))

  if cache_it then
    local default_ttl = 86400 -- in secs
    dbcache_store_query(data, default_ttl)
  end

  -- exported functions to lua from c:
  -- clean_cache_for_table(table_name)
  -- clean_cache_for_queries(fingerprint)
end
