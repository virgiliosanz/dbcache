on_select = function(query_info, data)
  print("[LUA] on_select")
  print("\tType: ", query_info.type)
  print("\tKey: ", query_info.key)
  print("\tFingerprint: ", query_info.fingerprint)
  print("\tTables: ", table.concat(query_info.tables, ", "))
  print("\tQuery: ", query_info.query)
  print("\tNormalized: ", query_info.normalized)

  print("\tdata: ", data)

  default_ttl = 86400 -- in secs
  -- dbcache_save_to_cache(query_info, default_ttl, data)

  -- exported functions to lua from c:
  -- clean_cache_for_table(table_name)
  -- clean_cache_for_queries(fingerprint)
end
