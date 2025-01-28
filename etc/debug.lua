Callbacks = {
  on_select = function(data)
    print("[LUA] Ejecutando debug_on_select con data:", data)

    return data
  end,

  on_insert = function(data)
    print("[LUA] Ejecutando debug_on_insert con data:", data)
    return data
  end,

  on_update = function(data)
    print("[LUA] Ejecutando debug_on_update con data:", data)
    return data
  end,

  on_create = function(data)
    print("[LUA] Ejecutando debug_on_create con data:", data)
    return data
  end,

  on_alter = function(data)
    print("[LUA] Ejecutando debug_on_alter con data:", data)
    return data
  end,

  on_procedure = function(data)
    print("[LUA] Ejecutando debug_on_procedure con data:", data)
    return data
  end,
}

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
    listen_port = 15210, -- oracle
    remote_port = 1521, -- oracle
    -- listen_port = 50001, -- db2
    -- remote_port = 50000, -- db2
    -- listen_port = 14330, -- mssql
    -- remote_port = 1433, -- mssql
    -- listen_port = 33060, -- mysql
    -- remote_port = 3306, -- mysql
    -- listen_port = 54320, -- pgsql
    -- remote_port = 5432, -- pgsql
    db_name = "debug",
    db_version = "X",
  },
  cache = {
    key_prefix = "dbc:debug",
    default_ttl = DefaultTTL,
  },
  callbacks = Callbacks,
}
