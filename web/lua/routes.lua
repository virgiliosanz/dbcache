local router = require("lib.router")
local dbc = require("lib.dbc")
local dashboard = require("views.pages.dashboard")
local queries = require("views.pages.queries")

local r = router.new()

r:match({

  GET = {
    -- Dashboard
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

    -- Queries
    ["/queries"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, queries.render(params))
    end,

    ["/queries/:d"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, queries.render(params))
    end,
  },

  POST = {
    ["/app/:id/comments"] = function(params)
      return "comment " .. params.comment .. " created on app " .. params.id
    end,
  },
})

return r
