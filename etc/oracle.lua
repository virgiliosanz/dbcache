Redis = {
  host = "127.0.0.1",
  port = 6379,
  -- username = "default",
  -- password = "redis",
  timeout = 500, -- 500 miliseconds = 0.5 secs
}
DefaultTTL = 86400

-- Configuración del programa
Config = {
  redis = Redis,
  proxy = {
    listen_addr = "0.0.0.0",
    listen_port = 15210,
    remote_host = "127.0.0.1",
    remote_port = 1521,
    db_name = "oracle",
    db_version = "21",
  },
  cache = {
    key_prefix = "dbc:ora",
    default_ttl = DefaultTTL,
  },
  callbacks = {
    on_select = "etc/on_select.lua",
    on_insert = "etc/on_insert.lua",
    on_update = "etc/on_update.lua",
    on_delete = "etc/on_delete.lua",
    on_create = "etc/on_create.lua",
    on_alter = "etc/on_alter.lua",
    on_drop = "etc/on_drop.lua",
    on_procedure = "etc/on_procedure.lua",
  },
  debug = {
    level = 1, -- 0=no protocol log, 1=write for each connection
    logs_path = "logs",
  },
}
