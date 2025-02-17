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
    remote_host = "192.168.0.33",
    -- listen_port = 15210, -- oracle
    -- remote_port = 1521, -- oracle
    -- listen_port = 50001, -- db2
    -- remote_port = 50000, -- db2
    -- listen_port = 14330, -- mssql
    -- remote_port = 1433, -- mssql
    -- listen_port = 33060, -- mysql
    -- remote_port = 3306, -- mysql
    listen_port = 54320, -- pgsql
    remote_port = 5432, -- pgsql
    db_name = "debug",
    db_version = "X",
  },
  cache = {
    key_prefix = "dbc:debug",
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
