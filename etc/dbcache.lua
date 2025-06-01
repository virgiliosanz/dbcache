local cache = { _version = "0.0.1" }

cache.default_ttl = 86400

cache.log = function(msg)
  -- local msg = string.format(fmt, arg)

  local info = debug.getinfo(2, "Sl")
  local lineinfo = info.short_src .. ":" .. info.currentline

  dbc_log(string.format("[%s] %s", lineinfo, msg))
end

cache.store_query = function(data, ttl)
  dbc_store_query(data, ttl)
end

-- Delete all queries using table except of type exception.
-- Concatenate strings if more than one exception is needed
cache.clean_queries_using_table = function(data, table_name, exceptions)
  dbc_clean_queries_in_table(data, table_name, exceptions)
end

return cache
