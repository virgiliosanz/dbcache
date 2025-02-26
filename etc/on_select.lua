on_select = function(query_info, data)
  print("[LUA] on_select")
  print("\tType: ", query_info.type)
  print("\tKey: ", query_info.key)
  print("\tFingerprint: ", query_info.fingerprint)
  print("\tTables: ", table.concat(query_info.tables, ", "))
  print("\tQuery: ", query_info.query)
  print("\tNormalized: ", query_info.normalized)

  print("\tdata: ", data)

  print("\tcache_it: ", cache_it, " tables: ", table.concat(query_info.tables, ", "))

  local default_ttl = 86400 -- in secs
  dbcache_store_query(data, default_ttl)

  -- exported functions to lua from c:
  -- dbcache_store_query(data, default_ttl)
  -- dbcache_clean_for_table(data, table_name)
  -- dbcache_clean_for_type(data, fingerprint)
  -- dbcache_clean_query(data, key)
end
