local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")
local json = require("lib.dkjson")
local pp = require("lib.pprint")

local M = {}

local r = dbc.reporting

local fingerprint_info = function(sess, fingerprint, secs)
  local info = dbc.fingerprint_info(sess, fingerprint)
  info.fingerprint = fingerprint
  info.secs = secs
  -- dbc.log("======== FINGERPRINT INFO =======")
  -- dbc.log(pp.pprint(info))
  return info
end

local queries_in_fingerprint = function(sess, fingerprint)
  local report = {}
  local queries_lst = dbc.queries_in_fingerprint(sess, fingerprint)
  local key

  for _, query in ipairs(queries_lst) do
    key = query:match("([^:]+)$")
    -- dbc.log(string.format("query: %s key: %s ", query, key))
    report[key] = dbc.query_info(sess, query)
  end
  -- dbc.log("======== QUERIES IN FINGERPRINT =======")
  -- dbc.log(pp.pprint(report))
  return report
end

local cleans_by_fingerprint = function(sess, fingerprint, secs)
  local report = {}
  local list = r.fingerprint_cleans_by_fingerprint(sess, secs, 1, fingerprint)
  if not list then
    return false
  end

  for _, value in pairs(list) do
    local fired_by = value.name
    local info = dbc.fingerprint_info(sess, fired_by)
    if info == false then
      info["type"] = "Unknown"
      info["sql"] = "unknown statement"
    end

    report[fired_by] = {
      stmt = info["type"],
      sql = info["sql"],
    }

    -- dbc.log(pp.pprint(value))

    if value.data[1][2] ~= nil then
      report[fired_by]["cleans"] = value.data[1][2]
    end
  end

  -- dbc.log("======== CLEANS BY FINGERPRINT =======")
  -- dbc.log(pp.pprint(report))
  return report
end

local cleans_fired_by = function(sess, fingerprint, secs)
  local report = {}
  local list = r.cleans_by_fingerprint(sess, secs, 1, fingerprint)
  if not list then
    return false
  end
  for _, value in pairs(list) do
    local invalidation = value.name
    local info = dbc.fingerprint_info(sess, invalidation)
    if info == false then
      info["type"] = "Unknown"
      info["sql"] = "unknown statement"
    end

    report[invalidation] = {
      stmt = info["type"],
      sql = info["sql"],
    }

    -- dbc.log(pp.pprint(value))

    if value.data[1][2] ~= nil then
      report[invalidation]["cleans"] = value.data[1][2]
    end
  end

  -- dbc.log("======== CLEANS BY FINGERPRINT =======")
  -- dbc.log(pp.pprint(report))
  return report
end

local data_for_select = function(sess, fingerprint, secs, num_values)
  local queries = queries_in_fingerprint(sess, fingerprint)
  -- dbc.log("======== QUERIES IN FINGERPRINT =======")
  -- dbc.log(queries)
  local cleans = cleans_by_fingerprint(sess, fingerprint, secs)
  -- dbc.log("======== CLEANS BY FINGERPRINT =======")
  -- dbc.log(queries)
  --
  local chart_hits = json.encode(r.hit_and_miss_for_fingerprint(sess, secs, num_values, fingerprint))
  -- dbc.log("======== HITS/MISS FOR FINGERPRINT =======")
  -- dbc.log(chart_hits)
  local chart_ips = json.encode(r.by_ips_for_fingerprint(sess, secs, num_values, fingerprint))
  -- dbc.log("======== BY IPS FOR FINGERPRINT =======")
  -- dbc.log(chart_ips)
  local chart_cleans = json.encode(r.cache_actions_for_fingerprint(sess, secs, num_values, fingerprint))
  -- dbc.log("======== CACHE ACTIONS FOR FINGERPRINT =======")
  -- dbc.log(chart_cleans)
  --
  local chart_timing = json.encode(r.timing_for_fingerprint(sess, secs, num_values, fingerprint))
  dbc.log("======== TIMINGS FOR FINGERPRINT =======")
  local kk = r.timing_for_fingerprint(sess, secs, num_values, fingerprint)
  -- dbc.log(chart_timing)

  return {
    queries = queries,
    cleans = cleans,

    chart_hits = chart_hits,
    chart_ips = chart_ips,
    chart_cleans = chart_cleans,
    chart_timing = chart_timing,
  }
end

local data_for_noselect = function(sess, fingerprint, secs, num_values)
  local cleans_fired = cleans_fired_by(sess, fingerprint, secs)
  -- dbc.log("======== CLEANS FIRED =======")
  -- dbc.log(cleans_fired)

  local chart_hits = json.encode(r.hit_and_miss_for_fingerprint(sess, secs, num_values, fingerprint))
  -- dbc.log("======== HITS/MISS FOR FINGERPRINT =======")
  -- dbc.log(chart_hits)
  local chart_ips = json.encode(r.by_ips_for_fingerprint(sess, secs, num_values, fingerprint))
  -- dbc.log("======== BY IPS FOR FINGERPRINT =======")
  -- dbc.log(chart_ips)
  local chart_cleans = json.encode(r.cleans_by_fingerprint(sess, secs, num_values, fingerprint))
  -- dbc.log("======== BY IPS FOR FINGERPRINT =======")
  -- dbc.log(chart_cleans)
  --


  return {
    cleans_fired = cleans_fired,
    chart_hits = chart_hits,
    chart_ips = chart_ips,
    chart_cleans = chart_cleans,
  }
end

M.render = function(sess, fingerprint, secs)
  local num_values = 40
  local content = ""
  local tplpath = ""
  local data = {}

  local info = fingerprint_info(sess, fingerprint, secs)
  if info.type == "select" then
    data = data_for_select(sess, fingerprint, secs, num_values)
    tplpath = "tpl/pages/query_select.etlua"
  else
    data = data_for_noselect(sess, fingerprint, secs, num_values)
    tplpath = "tpl/pages/query_noselect.etlua"
  end
  data.info = info

  content = tpl.render(tplpath, data)
  local html = tpl.render("tpl/layout.etlua", {
    partials = view_partials.render(sess, 2),
    page = { title = "Query: " .. fingerprint, content = content },
  })

  return html
end

return M
