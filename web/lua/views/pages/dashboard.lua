local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")

local M = {}

M.render = function(params)
  local partials = view_partials.render(1)

  local content = tpl.render("tpl/pages/dashboard.etlua", nil)
  local page = { title = "Dashboard", content = content }

  local html = tpl.render("tpl/layout.etlua", { partials = partials, page = page })

  return html
end

return M
