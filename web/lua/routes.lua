local router = require("lib.router")
local dbc = require("lib.dbc")
local dashboard = require("views.pages.dashboard")

local r = router.new()

r:match({

  GET = {
    -- Dashboard (index)
    ["/"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, dashboard.render(params))
    end,

    ["/dashboard/json"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "application/json")
      dbc.http_set_body(params.req, dashboard.json(params))
    end,
    ["/dashboard/json/:d"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "application/json")
      dbc.http_set_body(params.req, dashboard.json(params))
    end,
  },

  POST = {
    ["/app/:id/comments"] = function(params)
      return "comment " .. params.comment .. " created on app " .. params.id
    end,
  },
})

return r
