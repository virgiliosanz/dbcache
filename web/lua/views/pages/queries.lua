local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")
local json = require("lib.dkjson")
local pp = require("lib.pprint")

local M = {}

local fill_with_list = function(params, queries, list, field)
  local fingerprint = ""
  local info = {}

  if not list then
    return queries
  end

  for _, value in pairs(list) do
    fingerprint = value.name
    if queries[fingerprint] == nil then
      info = dbc.fingerprint_info(params.req, fingerprint)
      if info == false then
        info["type"] = "Unknown"
        info["sql"] = "unknown statement"
      end

      queries[fingerprint] = {
        sql = info["sql"],
        stmt = info["type"],
        hits = 0,
        misses = 0,
        cached = 0,
        cleans = 0,
      }
    end
    if value.data[1][2] ~= nil then
      queries[fingerprint][field] = value.data[1][2]
    end
  end

  return queries
end

local fingerprints_info = function(params, secs)
  local num_values = 1

  local queries = {}
  local r = dbc.reporting
  local req = params.req

  queries = fill_with_list(params, queries, r.hits_by_fingerprints(req, secs, num_values), "hits")
  queries = fill_with_list(params, queries, r.misses_by_fingerprints(req, secs, num_values), "misses")
  queries = fill_with_list(params, queries, r.cached_by_fingerprints(req, secs, num_values), "cached")
  queries = fill_with_list(params, queries, r.cleans_by_fingerprints(req, secs, num_values), "cleans")

  for fingerprint, data in pairs(queries) do
    queries[fingerprint]["requests"] = data.misses + data.hits
    queries[fingerprint]["hit_ratio"] = string.format("%.1f", 100 * data.hits / (data.misses + data.hits))
  end

  return queries
end

local options_selected = function(secs)
  dbc.log(secs)
  local options = {
    { secs = 60,    desc = "Last Minute" },
    { secs = 300,   desc = "5 Minutes" },
    { secs = 900,   desc = "15 Minutes" },
    { secs = 3600,  desc = "One Hour" },
    { secs = 14400, desc = "4 Hours" },
    { secs = 28800, desc = "8 Hours" },
    { secs = 86400, desc = "Last Day" },
  }
  for i, option in ipairs(options) do
    if option.secs == secs then
      options[i].selected = "selected"
    else
      options[i].selected = ""
    end
  end
  return options
end

M.render = function(params)
  local secs = 300
  if params["d"] ~= nil then
    secs = tonumber(params.d)
  end

  local queries = fingerprints_info(params, secs)
  local duration = options_selected(secs)

  dbc.log(pp.pprint(duration))
  local content = tpl.render("tpl/pages/queries.etlua", { queries = queries, duration = duration })

  local partials = view_partials.render(params, 2)
  local page = { title = "Queries", content = content }
  local html = tpl.render("tpl/layout.etlua", { partials = partials, page = page })

  return html
end

return M
