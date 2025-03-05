#pragma once

#include <event2/bufferevent.h>

#include <dbcache/cache.h>
#include <dbcache/proxy.h>
#include <dbcache/query.h>

typedef struct db_protocol_net {
        int conn_id;
        // Points to proxy, it comes in db_protocol_new
        proxy_t *proxy;
        char     client_ip[INET6_ADDRSTRLEN + 1];
        int      client_port;
        // Points to structs that comes in db_protocol_new
        struct bufferevent *client_bev;
        struct bufferevent *server_bev;

} db_protocol_net_t;

typedef struct db_protocol_session {
        // requests from server
        sds_array_t *streams;
        // query info data of current requests session
        query_info_t *qi;
        // Starting of the session
        struct timeval start;
        // end of the session
        struct timeval end;

} db_protocol_session_t;

typedef struct db_protocol db_protocol_t;
typedef struct db_protocol_db {
        // pointer to DB_STMTS = list of staments we are interested on
        const char **sql_stmts;

        // DB Brand data and callbacks
        // We are responsible of calling free_db_data at the end...
        void *db_data;
        void (*client_req)(db_protocol_t *dbp, const char *buff, size_t n);
        void (*server_req)(db_protocol_t *dbp, const char *buff, size_t n);
        void (*free_db_data)(db_protocol_t *dpb);

} db_protocol_db_t;

typedef struct db_protocol {
        db_protocol_net_t     net;
        db_protocol_session_t session;
        db_protocol_db_t      db;
        cache_t              *cache;

} db_protocol_t;

// The proxy calls this functions on open and close connection
db_protocol_t *db_protocol_new(size_t              conn_id,
                               proxy_t            *proxy,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev);
void           db_protocol_free(db_protocol_t *dbp);

void db_protocol_new_session(db_protocol_t *dbp);
void db_protocol_add_server_request(db_protocol_t *dbp,
                                    const char    *stream,
                                    const size_t   n);
void db_protocol_end_session(db_protocol_t *dbp);
