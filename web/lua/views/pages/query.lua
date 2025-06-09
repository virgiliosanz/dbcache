local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")
-- local json = require("lib.dkjson")

local M = {}

M.render = function(sess, q)
  local partials = view_partials.render(sess, 1)

  -- local content = tpl.render("tpl/pages/query.etlua", nil)
  local content = "<h1>Hola q: " .. q .. "</h1>"
  local page = { title = "Dashboard", content = content }

  local html = tpl.render("tpl/layout.etlua", { partials = partials, page = page })

  return html
end

return M
