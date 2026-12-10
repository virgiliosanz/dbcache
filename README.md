# dbcache

A caching proxy for databases, written in C. It sits between your application and
the database, speaks the database's own wire protocol on both sides, and answers
repeated `SELECT`s from Redis. Writes invalidate the cached results of the tables
they touch. Which queries are cached, for how long, and what invalidates them is
decided by small Lua scripts that you can edit.

```
 application ──(PostgreSQL protocol)──▶ dbcproxy ──(same protocol)──▶ PostgreSQL
                                           │
                                  Redis · Lua hooks · web console
```

The application keeps its driver and its SQL: it only connects to the proxy's
address instead of the database's. Nothing is translated.

> **Status: experimental and frozen.** This is the first version of the idea. It
> works with **PostgreSQL** only. The `mysql.lua`, `mssql.lua`, `oracle.lua` and
> `db2.lua` files in `etc/` are configuration sketches for other engines, and
> `docs/` holds notes on their protocols; those proxies are not implemented here.
> The project is not under active development.

## What is in the box

| Piece | What it does |
|-------|--------------|
| `dbcproxy` | The proxy. Parses each statement (with `libpg_query`, the PostgreSQL parser), works out the tables it reads or writes and a fingerprint of its normalized form, and calls a Lua hook. |
| `dbcwebconsole` | A web console on port 9999 with a dashboard, the list of queries and their cache statistics, and the Lua hooks. Charts use ApexCharts and tables use DataTables. |
| `etc/*.lua` | The configuration file and one Lua hook per statement type (`on_select`, `on_insert`, `on_update`, `on_delete`, `on_create`, `on_alter`, `on_drop`, `on_procedure`, `on_unknown`). |

By default, `on_select.lua` stores every `SELECT` result for 24 hours
(`cache.default_ttl`), and the insert, update and delete hooks remove the cached
queries that use any table the statement touches. You can change both: an
exception list lets a write leave chosen queries in the cache.

## Requirements

- Linux with a C compiler, `cmake` (3.25 or newer) and `make`
- Redis, reachable by the proxy (default `127.0.0.1:6379`)
- A PostgreSQL server (`compose.yaml` starts one for testing)
- Network access during the first build: CMake downloads and builds hiredis, Lua,
  libevent, libpg_query and xxHash

On Debian or Ubuntu:

```sh
sudo apt-get install cmake build-essential
```

## Build and run

```sh
make          # configure and build; binaries are written to bin/
make run      # start dbcproxy and dbcwebconsole in the background
make stop     # stop them
make test     # run the test suite
```

With the default configuration, point your application at the proxy instead of
PostgreSQL: host `127.0.0.1`, port **54320**. Open the console at
http://localhost:9999. Logs go to `build/logs/`.

To try it quickly, `docker compose up -d postgresql` starts a PostgreSQL
(`compose.yaml`, test credentials only) on port 5432, which is what the default
configuration forwards to.

## Configuration

The proxy and the console read the **same file**: `etc/pgsql.lua`. It is a Lua
script that sets one `Config` table:

```lua
Config = {
  redis = {
    host = "127.0.0.1", port = 6379,
    -- username / password if your Redis needs them
    key_prefix = "dbc:pgsql",       -- namespace for every key the proxy writes
  },
  proxy = {                         -- read by dbcproxy
    listen_addr = "0.0.0.0", listen_port = 54320,
    remote_host = "127.0.0.1", remote_port = 5432,   -- the real database
  },
  callbacks = {                     -- one Lua hook per statement type
    on_select = "etc/on_select.lua", -- ...
  },
  web = {                           -- read by dbcwebconsole
    listen_addr = "0.0.0.0", port = 9999,
    docroot = "web/www", lua_index = "web/lua/index.lua",
  },
}
```

> **Security: change the listen addresses before using this anywhere but your own
> machine.** The sample file uses `0.0.0.0`, which listens on every network
> interface, for both the proxy and the console. The console has no
> authentication. Set `web.listen_addr` to `127.0.0.1` (and `proxy.listen_addr`
> too if only local applications connect) unless you put them behind a firewall or
> a reverse proxy. The PostgreSQL password in `compose.yaml`
> is only for local testing; change it if you reuse that file.

## Writing cache rules

Each hook is a Lua function that receives what the proxy knows about the
statement and the session:

```lua
cache = require("etc/dbcache")

on_select = function(query_info, session)
  -- query_info: key, fingerprint, tables, query, normalized, type
  cache.store_query(session, cache.default_ttl)   -- cache this result for a day
end
```

```lua
on_update = function(query_info, session)
  for _, t in pairs(query_info.tables) do
    cache.clean_queries_using_table(session, t, "")   -- drop cached queries on t
  end
end
```

`etc/dbcache.lua` defines the helpers (`store_query`, `clean_queries_using_table`,
`log`). The commented lines in `etc/on_select.lua` show how to log the key,
fingerprint, tables and normalized text of each statement.

## Repository layout

```
src/bin/     dbcproxy.c, dbcwebconsole.c
src/lib/     proxy, query analysis, Redis, HTTP server, Lua bridge, config
src/tests/   unit tests (queries, cache, config, Lua, Redis, strings, ...)
etc/         configuration and Lua hooks
web/         console: Lua routes, templates and static assets
docs/        protocol notes (PostgreSQL, MySQL, SQL Server, Oracle, Db2)
```

## License

[Apache License 2.0](LICENSE). Third-party components and their licenses are listed
in [NOTICE](NOTICE).

## References

- https://cast.ai/database-optimization/
- https://www.embedded.com/seventeen-steps-to-safer-c-code
- http://c.learncodethehardway.org/book/
