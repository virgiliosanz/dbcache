local router = require("lib.router")
local dbc = require("lib.dbc")
local dashboard = require("views.pages.dashboard")
local queries = require("views.pages.queries")
local query = require("views.pages.query")
local triggers = require("views.pages.triggers")

local r = router.new()

local default_secs = 300

r:match({

  GET = {
    -- Dashboard
    ["/"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, dashboard.render(params.req))
    end,

    ["/dashboard/json"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "application/json")
      dbc.http_set_body(params.req, dashboard.json(params.req, default_secs))
    end,
    ["/dashboard/json/:d"] = function(params)
      local secs = params.d == nil and default_secs or params.d
      dbc.http_add_header(params.req, "Content-Type", "application/json")
      dbc.http_set_body(params.req, dashboard.json(params.req, secs))
    end,

    -- Queries
    ["/queries"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, queries.render(params.req, default_secs))
    end,

    ["/queries/:d"] = function(params)
      local secs = params.d == nil and default_secs or params.d
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, queries.render(params.req, secs))
    end,

    -- query
    ["/query/:q"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, query.render(params.req, params.q, default_secs))
    end,

    ["/query/:q/:d"] = function(params)
      local secs = params.d == nil and default_secs or params.d
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, query.render(params.req, params.q, secs))
    end,

    -- triggers
    ["/triggers"] = function(params)
      dbc.http_add_header(params.req, "Content-Type", "text/html; charset=UTF-8")
      dbc.http_set_body(params.req, triggers.render(params.req))
    end,
  },

  -- POST Sample!
  --
  -- POST = {
  --   ["/app/:id/comments"] = function(params)
  --     return "comment " .. params.comment .. " created on app " .. params.id
  --   end,
  -- },
})

return r
