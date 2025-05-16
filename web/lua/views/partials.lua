local dbc = require("lib.dbc")
local tpl = require("lib.tpl")
local pp = require("lib.pprint")

local partials = {}

partials.navbar = function()
  -- TODO: Get this data from server...
  local data = {
    db_name = "PgSQL",
    db_host = "192.168.0.33",
    db_port = 5432,

    listen_port = 54320,

    redis_host = "192.168.0.11",
    redis_port = 6379,
    redis_prefix = "dbc:pgsql",

    user = "Virgilio Sanz",
  }
  return tpl.render("tpl/partials/navbar.etlua", { data = data })
end

partials.sidebar = function(option)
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

partials.footer = function()
  return tpl.render("tpl/partials/footer.etlua", { data = nil })
end

partials.render = function(option)
  return {
    navbar = partials.navbar(),
    sidebar = partials.sidebar(option),
    footer = partials.footer(),
  }
end

return partials
