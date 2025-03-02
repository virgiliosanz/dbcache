local cache = { _version = "0.0.1" }

cache.default_ttl = 86400

cache.log = function(msg)
  -- local msg = string.format(fmt, arg)

  local info = debug.getinfo(2, "Sl")
  local lineinfo = info.short_src .. ":" .. info.currentline

  dbcache_log(string.format("[%s] %s", lineinfo, msg))
end

cache.store_query = function(data, ttl)
  dbcache_store_query(data, ttl)
end

cache.clean_query = function(data, query_id)
  dbcache_clean_query(data, query_id)
end

cache.clean_queries_using_table = function(data, table_name)
  dbcache_clean_queries_in_table(data, table_name)
end

cache.clean_queries_of_type = function(data, fingerprint)
  dbcache_clean_queries_of_type(data, fingerprint)
end

return cache
