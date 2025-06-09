local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")
local json = require("lib.dkjson")

local M = {}

M.render = function(sess)
  local partials = view_partials.render(sess, 1)

  local content = tpl.render("tpl/pages/dashboard.etlua", nil)
  local page = { title = "Dashboard", content = content }

  local html = tpl.render("tpl/layout.etlua", { partials = partials, page = page })

  return html
end

M.json = function(sess, secs)
  local num_values = 60

  local r = dbc.reporting
  local data = {
    globals = {
      last_x_secs = secs,
      connections = r.connections(sess),
      hit_ratio = r.hit_ratio(sess, secs),
      queries_per_sec = r.queries_per_sec(sess, secs),
    },
    reports = {
      hit_and_miss = r.hit_and_miss(sess, secs, num_values),
      -- by_finger_prints = dbc.reporting_by_fingerprints(sess, secs, num_values),
      saves_and_cleans = r.cache_by_action(sess, secs, num_values),
      by_ips = r.by_ips(sess, secs, num_values),
      by_sql = r.by_sql(sess, secs, num_values),
    },
  }

  return json.encode(data, { indent = true })
end

return M
