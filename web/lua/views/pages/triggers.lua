local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local view_partials = require("views.partials")
-- local json = require("lib.dkjson")
local pp = require("lib.pprint")
local open = io.open

local M = {}

local function read_file(path)
  local file = open(path, "r") -- r read mode and b binary mode
  if not file then
    return nil
  end
  local content = file:read("*a") -- *a or *all reads the whole file
  file:close()
  return content
end

local load_triggers = function(sess)
  local config = dbc.config(sess)
  local report = {}

  for _, callback in ipairs(config.callbacks) do
    report[callback.func_name] = {
      file = callback.lua_file,
      content = read_file(callback.lua_file),
    }
  end

  return report
end

M.render = function(sess)
  local triggers = load_triggers(sess)
  -- dbc.log(pp.pprint({ triggers = triggers }))

  local content = tpl.render("tpl/pages/triggers.etlua", { triggers = triggers })

  local partials = view_partials.render(sess, 3)
  local page = { title = "Queries", content = content }
  local html = tpl.render("tpl/layout.etlua", { partials = partials, page = page })

  return html
end

return M
