local router = require("lib.router")
local dbc = require("lib.dbc")
local index = require("views.pages.dashboard")

local r = router.new()

r:match({

  GET = {
    ["/hello"] = function(params)
      dbc.http_set_body(params.req, "someone said hello")
    end,

    ["/hello/:name"] = function(params)
      dbc.http_set_body(params.req, "hello " .. params.name)
    end,

    ["/"] = function(params)
      dbc.http_set_body(params.req, index.render(params))
    end,
  },

  POST = {
    ["/app/:id/comments"] = function(params)
      return "comment " .. params.comment .. " created on app " .. params.id
    end,
  },
})

return r
