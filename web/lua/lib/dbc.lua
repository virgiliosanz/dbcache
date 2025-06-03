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

-- Returns a table with config_s defined en config.h
dbc.config = function(req)
  return dbc_config(req)
end

dbc.fingerprint_info = function(req, fingerprint)
  return dbc_fingerprint_info(req, fingerprint)
end

dbc.reporting = {}
-- Dashboard
dbc.reporting.connections = function(req)
  return dbc_connections(req)
end

dbc.reporting.hit_ratio = function(req, duration)
  return dbc_hit_ratio(req, duration)
end

dbc.reporting.queries_per_sec = function(req, duration)
  return dbc_queries_per_sec(req, duration)
end

dbc.reporting.hit_and_miss = function(req, duration, n)
  return dbc_reporting_hit_and_miss(req, duration, n)
end

dbc.reporting.cache_by_action = function(req, duration, n)
  return dbc_reporting_cache_by_action(req, duration, n)
end

dbc.reporting.by_ips = function(req, duration, n)
  return dbc_reporting_by_ips(req, duration, n)
end

dbc.reporting.by_sql = function(req, duration, n)
  return dbc_reporting_by_sql(req, duration, n)
end

-- queries:
dbc.reporting.hits_by_fingerprints = function(req, duration, n)
  return dbc_reporting_hits_by_fingerprints(req, duration, n)
end

dbc.reporting.misses_by_fingerprints = function(req, duration, n)
  return dbc_reporting_misses_by_fingerprints(req, duration, n)
end

dbc.reporting.cached_by_fingerprints = function(req, duration, n)
  return dbc_reporting_cached_by_fingerprints(req, duration, n)
end

dbc.reporting.cleans_by_fingerprints = function(req, duration, n)
  return dbc_reporting_cleans_by_fingerprints(req, duration, n)
end

return dbc
