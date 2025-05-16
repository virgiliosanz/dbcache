local dbc = { _version = "0.0.1" }

dbc.default_ttl = 86400

dbc.log = function(msg)
  -- local msg = string.format(fmt, arg)

  local info = debug.getinfo(2, "Sl")
  local lineinfo = info.short_src .. ":" .. info.currentline

  return dbc_log(string.format("[%s] %s", lineinfo, msg))
end

dbc.store_query = function(data, ttl)
  return dbc_store_query(data, ttl)
end

dbc.clean_query = function(data, query_id)
  return dbc_clean_query(data, query_id)
end

dbc.clean_queries_using_table = function(data, table_name)
  return dbc_clean_queries_in_table(data, table_name)
end

dbc.clean_queries_of_type = function(data, fingerprint)
  return dbc_clean_queries_of_type(data, fingerprint)
end

dbc.http_add_header = function(req, name, value)
  return dbc_http_add_header(req, name, value)
end

dbc.http_set_body = function(req, body)
  return dbc_http_set_body(req, body)
end

dbc.http_send = function(req, status, reason)
  return dbc_http_send(req, status, reason)
end

return dbc
