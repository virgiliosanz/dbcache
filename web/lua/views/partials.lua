local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local pp = require("lib.pprint")

local partials = {}

partials.navbar = function(params)
  local config = dbc.config(params.req)
  -- dbc.log(pp.pprint(config))

  local session = { user = "Virgilio Sanz" }

  return tpl.render("tpl/partials/navbar.etlua", { config = config, session = session })
end

partials.sidebar = function(params, option)
  local opt = {
    { -- dashboard
      url = "/",
      class = "",
    },
    {
      url = "/tables",
      class = "",
    },
    {
      url = "/statements",
      class = "",
    },
    {
      url = "/queries",
      class = "",
    },
    {
      url = "/scripts",
      class = "",
    },
  }

  opt[option].class = 'class="is-active"'

  return tpl.render("tpl/partials/sidebar.etlua", { opt = opt })
end

partials.footer = function(params)
  return tpl.render("tpl/partials/footer.etlua", nil)
end

partials.render = function(params, option)
  return {
    navbar = partials.navbar(params),
    sidebar = partials.sidebar(params, option),
    footer = partials.footer(params),
  }
end

return partials
