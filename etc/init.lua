OraCallbacks = {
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

GlobalRedis = {
  host = "127.0.0.1",
  port = 6379,
  -- username = "default",
  -- password = "redis",
  timeout = 500, -- 500 miliseconds = 0.5 secs
}
DefaultTTL = 86400

-- Configuración del programa
Config = {
  ora = {
    redis = GlobalRedis,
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
    callbacks = OraCallbacks,
  },
  db2 = {
    redis = GlobalRedis,
    proxy = {
      listen_addr = "0.0.0.0",
      listen_port = 50001,
      remote_host = "192.168.0.33",
      remote_port = 50000,
      db_name = "db2",
      db_version = "X",
    },
    cache = {
      key_prefix = "dbc:db2",
      default_ttl = DefaultTTL,
    },
    callbacks = OraCallbacks,
  },
  mssql = {
    redis = GlobalRedis,
    proxy = {
      listen_addr = "0.0.0.0",
      listen_port = 14330,
      remote_host = "192.168.0.33",
      remote_port = 1433,
      db_name = "mssql",
      db_version = "X",
    },
    cache = {
      key_prefix = "dbc:mmsql",
      default_ttl = DefaultTTL,
    },
    callbacks = OraCallbacks,
  },
  psql = {
    redis = GlobalRedis,
    proxy = {
      listen_addr = "0.0.0.0",
      listen_port = 54320,
      remote_host = "192.168.0.33",
      remote_port = 5432,
      db_name = "postgresql",
      db_version = "X",
    },
    cache = {
      key_prefix = "dbc:psql",
      default_ttl = DefaultTTL,
    },
    callbacks = OraCallbacks,
  },
  mysql = {
    redis = GlobalRedis,
    proxy = {
      listen_addr = "0.0.0.0",
      listen_port = 33060,
      remote_host = "192.168.0.33",
      remote_port = 3306,
      db_name = "mysql",
      db_version = "X",
    },
    cache = {
      key_prefix = "dbc:mysql",
      default_ttl = DefaultTTL,
    },
    callbacks = OraCallbacks,
  },
}
