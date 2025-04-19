local dbc = { _version = "0.0.1" }

dbc.default_ttl = 86400

dbc.log = function(msg)
  -- local msg = string.format(fmt, arg)

  local info = debug.getinfo(2, "Sl")
  local lineinfo = info.short_src .. ":" .. info.currentline

  dbc_log(string.format("[%s] %s", lineinfo, msg))
end

dbc.store_query = function(data, ttl)
  dbc_store_query(data, ttl)
end

dbc.clean_query = function(data, query_id)
  dbc_clean_query(data, query_id)
end

dbc.clean_queries_using_table = function(data, table_name)
  dbc_clean_queries_in_table(data, table_name)
end

dbc.clean_queries_of_type = function(data, fingerprint)
  dbc_clean_queries_of_type(data, fingerprint)
end

dbc.send_http_response = function(req, headers, body)
  return dbc_send_http_response(req, headers, body)
end

return dbc
