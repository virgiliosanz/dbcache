Callbacks = {
  on_select = function(data)
    print("[LUA] Ejecutando mydb1_on_select con data:", data)

    return data
  end,

  on_insert = function(data)
    print("[LUA] Ejecutando mydb1_on_insert con data:", data)
    return data
  end,

  on_update = function(data)
    print("[LUA] Ejecutando mydb1_on_update con data:", data)
    return data
  end,

  on_create = function(data)
    print("[LUA] Ejecutando mydb1_on_create con data:", data)
    return data
  end,

  on_alter = function(data)
    print("[LUA] Ejecutando mydb1_on_alter con data:", data)
    return data
  end,

  on_procedure = function(data)
    print("[LUA] Ejecutando mydb1_on_procedure con data:", data)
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
    listen_port = 54320,
    remote_host = "192.168.0.33",
    remote_port = 5432,
    db_name = "pgsql",
    db_version = "X",
  },
  cache = {
    key_prefix = "dbc:pgsql",
    default_ttl = DefaultTTL,
  },
  callbacks = Callbacks,
}
