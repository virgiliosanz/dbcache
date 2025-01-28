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
  callbacks = Callbacks,
}
