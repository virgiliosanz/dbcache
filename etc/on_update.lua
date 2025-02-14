on_update = function(query_info)
  print("[LUA] on_update")
  print("\tType: ", query_info.type)
  print("\tKey: ", query_info.key)
  print("\tFingerprint: ", query_info.fingerprint)
  print("\tTables: ", table.concat(query_info.tables, ", "))
  print("\tQuery: ", query_info.query)
  print("\tNormalized: ", query_info.normalized)

  -- exported functions to lua from c:
  -- clean_cache_for_table(table_name)
  -- clean_cache_for_queries(fingerprint)

  -- Return true if the query type is update, false otherwise
  return query_info.type == 3
end
