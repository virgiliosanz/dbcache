local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")
-- local json = require("lib.dkjson")
-- local pp = require("lib.pprint")

local M = {}

local fill_with_list = function(sess, queries, list, field)
  local fingerprint = ""
  local info = {}

  if not list then
    return queries
  end

  for _, value in pairs(list) do
    fingerprint = value.name
    if queries[fingerprint] == nil then
      info = dbc.fingerprint_info(sess, fingerprint)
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

local fingerprints_info = function(sess, secs)
  local num_values = 1

  local queries = {}
  local r = dbc.reporting

  queries = fill_with_list(sess, queries, r.hits_by_fingerprints(sess, secs, num_values), "hits")
  queries = fill_with_list(sess, queries, r.misses_by_fingerprints(sess, secs, num_values), "misses")
  queries = fill_with_list(sess, queries, r.cached_by_fingerprints(sess, secs, num_values), "cached")
  queries = fill_with_list(sess, queries, r.cleans_by_fingerprints(sess, secs, num_values), "cleans")

  for fingerprint, data in pairs(queries) do
    queries[fingerprint]["requests"] = data.misses + data.hits
    queries[fingerprint]["hit_ratio"] = string.format("%.1f", 100 * data.hits / (data.misses + data.hits))
  end

  return queries
end

M.render = function(sess, secs)

  local content = tpl.render("tpl/pages/queries.etlua", {
    queries = fingerprints_info(sess, secs),
    secs = secs,
  })
  local partials = view_partials.render(sess, 2)
  local page = { title = "Queries", content = content }

  local html = tpl.render("tpl/layout.etlua", { partials = partials, page = page })

  return html
end

return M
