local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local pp = require("lib.pprint")

local partials = {}

partials.navbar = function(sess)
  local config = dbc.config(sess)
  -- dbc.log(pp.pprint(config))

  local session = { user = "Virgilio Sanz" }

  return tpl.render("tpl/partials/navbar.etlua", { config = config, session = session })
end

partials.sidebar = function(sess, option)
  local opt = {
    { -- dashboard
      url = "/",
      class = "",
    },
    {
      url = "/queries",
      class = "",
    },
    {
      url = "/triggers",
      class = "",
    },
  }

  opt[option].class = 'class="is-active"'

  return tpl.render("tpl/partials/sidebar.etlua", { opt = opt })
end

partials.footer = function(sess)
  return tpl.render("tpl/partials/footer.etlua", nil)
end

partials.render = function(sess, option)
  return {
    navbar = partials.navbar(sess),
    sidebar = partials.sidebar(sess, option),
    footer = partials.footer(sess),
  }
end

return partials
