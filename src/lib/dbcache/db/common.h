#pragma once

#include <event2/buffer.h>
#include <event2/bufferevent.h>
#include <event2/event.h>
#include <event2/util.h>

#include <dbcache/cache.h>
#include <dbcache/proxy.h>
#include <dbcache/query.h>

#include <netinet/in.h>

typedef struct db_protocol {
    // network info
    int      conn_id;
    proxy_t *proxy;

    char client_ip[INET6_ADDRSTRLEN + 1];
    int  client_port;

    struct bufferevent *client_bev;
    struct bufferevent *server_bev;

    // pointer to DB_STMTS = list of staments we are interested on
    const char **sql_stmts;

    // redis cache
    cache_t *cache;

    // DB Brand data and callbacks
    void *db_data;
    // bool (*client_req)(struct db_protocol *dbp, const char *stream, size_t
    // n); bool (*server_req)(struct db_protocol *dbp, const char *stream,
    // size_t n);
    bool (*client_req)(struct db_protocol *dbp, const char *buff, size_t n);
    bool (*server_req)(struct db_protocol *dbp, const char *buff, size_t n);
    void (*free_db_data)(struct db_protocol *dpb);

} db_protocol_t;

// The proxy calls this functions on open and close connection
db_protocol_t *db_protocol_new(size_t              conn_id,
                               proxy_t            *proxy,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev);
void           db_protocol_free(db_protocol_t *dbp);
