-- Configuración del programa
Config = {
  redis = {
    host = "127.0.0.1",
    port = 6379,
    -- username = "default",
    -- password = "redis",
    connect_timeout = 10000,
    net_readwrite_timeout = 5000,
    num_redis_socks = 20,
    connect_failure_retry_delay = 1,
    key_prefix = "dbc:debug",
  },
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
    remote_port = 5432,  -- pgsql
    db_name = "debug",
    db_version = "X",
  },
  callbacks = {
    on_unknown = "etc/test/on_unknown.lua",
    on_select = "etc/test/on_select.lua",
    on_insert = "etc/test/on_insert.lua",
    on_update = "etc/test/on_update.lua",
    on_delete = "etc/test/on_delete.lua",
    on_create = "etc/test/on_create.lua",
    on_alter = "etc/test/on_alter.lua",
    on_drop = "etc/test/on_drop.lua",
    on_procedure = "etc/test/on_procedure.lua",
  },
  debug = {
    verbosity = 5, -- 1: warn, 2: info, 3: trace
  },
  web = {
    listen_addr = "0.0.0.0",
    port = "8080",
    docroot = "web/www",
    lua_entry = "web/lua/index.lua",
  },
}
