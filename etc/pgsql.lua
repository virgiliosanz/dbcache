-- Configuración del programa
Config = {
  redis = {
    host = "127.0.0.1",
    port = 6379,
    -- username = "default",
    -- password = "redis",
    connect_timeout = 10000,
    net_readwrite_timeout = 5000,
    num_redis_socks = 10,
    connect_failure_retry_delay = 1,

    key_prefix = "dbc:pgsql",
  },
  proxy = {
    listen_addr = "0.0.0.0",
    listen_port = 54320,
    remote_host = "192.168.0.33",
    remote_port = 5432,
    db_name = "pgsql",
    db_version = "X",
  },
  callbacks = {
    on_unknown = "etc/on_unknown.lua",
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
    verbosity = 3, -- 1: warn, 2: info, 3: trace, 4: verbose debug
  },
  -- metrics = {
  --   live = { duration = second(1), ttl = minutes(30) },
  --   one_minute = { duration = minutes(1), ttl = hours(24) },
  --   ten_minutes = { duration = minutes(10), ttl = days(7) },
  --   one_hour = { duration = hours(1), ttl = days(31) },
  -- },
}
