local M = {}

function M.new(handlers)
  return function(handler)
    return handlers[handler]
  end
end

return M
