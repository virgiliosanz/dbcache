on_procedure = function(query_info, data)
  print("[LUA] on_procedure")
  print("\tType: ", query_info.type)
  print("\tKey: ", query_info.key)
  print("\tFingerprint: ", query_info.fingerprint)
  print("\tTables: ", table.concat(query_info.tables, ", "))
  print("\tQuery: ", query_info.query)
  print("\tNormalized: ", query_info.normalized)

  print("\tdata: ", data)

  -- exported functions to lua from c:
  -- clean_cache_for_table(table_name)
  -- clean_cache_for_queries(fingerprint)
end
