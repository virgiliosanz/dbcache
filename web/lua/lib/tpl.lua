local etlua = require("lib.etlua")
local dbc = require("lib/dbc")
local pp = require("lib/pprint")

local tpl = {}

local get_tpl_path = function()
  -- Obtiene la ruta completa del script
  local script_path = debug.getinfo(1, "S").source:sub(2)

  -- Elimina el nombre del archivo para obtener la ruta del directorio padre
  local parent_path = script_path:match("(.*/)")

  -- Elimina el nombre del directorio padre para obtener la ruta del directorio abuelo
  local grandparent_path = parent_path:match("(.*/)")

  -- return grandparent_path .. "../tpl/"
  return grandparent_path .. "../"
end

local read_file = function(filename)
  local file, err = io.open(get_tpl_path() .. filename, "r")
  if not file then
    return nil, err
  end

  local content = file:read("*a")
  file:close()

  return content
end

tpl.render = function(filename, context)
  local content, compiled, err
  content, err = read_file(filename)
  if not content then
    dbc.log("error reading file: '" .. filename .. "': " .. err)
    dbc.log("context: \n" .. pp.print(context))
    -- return nil, err
    return err
  end

  compiled, err = etlua.compile(content)
  if not compiled then
    dbc.log("error compiling tpl: '" .. filename .. "': " .. err)
    dbc.log("context: \n" .. pp.print(context))
    -- return nil, err
    return err
  end

  content, err = compiled(context)
  if not content then
    dbc.log("error appling context to tpl : '" .. filename .. "': " .. err)
    dbc.log("context: \n" .. pp.print(context))
    -- return nil, err
    return err
  end
  return content
end

return tpl
