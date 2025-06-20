local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")
local json = require("lib.dkjson")

local M = {}

M.render = function(params)
  local partials = view_partials.render(params, 1)

  local content = tpl.render("tpl/pages/dashboard.etlua", nil)
  local page = { title = "Dashboard", content = content }

  local html = tpl.render("tpl/layout.etlua", { partials = partials, page = page })

  return html
end

M.json = function(params)
  local secs = 300
  if params["d"] ~= nil then
    secs = params.d
  end

  local num_values = 30

  local data = {
    globals = {
      last_x_secs = secs,
      connections = dbc.connections(params.req),
      hit_ratio = dbc.hit_ratio(params.req, secs),
      queries_per_sec = dbc.queries_per_sec(params.req, secs),
    },
    reports = {
      hit_and_miss = dbc.reporting_hit_and_miss(params.req, secs, num_values),
      -- by_finger_prints = dbc.reporting_by_fingerprints(params.req, secs, num_values),
      saves_and_cleans = dbc.reporting_saves_and_cleans(params.req, secs, num_values),
      by_ips = dbc.reporting_by_ips(params.req, secs, num_values),
      by_sql = dbc.reporting_by_sql(params.req, secs, num_values),
    },
  }

  return json.encode(data, { indent = true })
end

return M
