local handlers = { hola = "Mundo", adios = "Vida", uno = "Uno", dos = "Dos" }

local web = require("handler").new(handlers)

print(web("hola"))
