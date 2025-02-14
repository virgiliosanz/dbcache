luaFunction = function(input)
  print("Lua function received id:", input.id, "name:", input.name)
  local result = processMyStruct(input)
  print("Lua result from c:", result.id, "name:", result.name)
  return result
end
