#pragma once

#include <event2/bufferevent.h>

#include <dbcache/cache.h>
#include <dbcache/proxy.h>
#include <dbcache/query.h>

typedef struct db_protocol {
        // network info
        struct {
                int conn_id;
                // Points to proxy, it comes in db_protocol_new
                proxy_t *proxy;
                char     client_ip[INET6_ADDRSTRLEN + 1];
                int      client_port;
                // Points to structs that comes in db_protocol_new
                struct bufferevent *client_bev;
                struct bufferevent *server_bev;
        } net;

        // db session and conf data
        struct {
                sds_array_t *streams; // requests from server
                const query_info_t
                    *qi; // query info data of current requests session
        } session;

        struct {
                // pointer to DB_STMTS = list of staments we are interested on
                const char **sql_stmts;

                // DB Brand data and callbacks
                // We are responsible of calling free_db_data at the end...
                void *db_data;
                bool (*client_req)(struct db_protocol *dbp,
                                   const char         *buff,
                                   size_t              n);
                bool (*server_req)(struct db_protocol *dbp,
                                   const char         *buff,
                                   size_t              n);
                void (*free_db_data)(struct db_protocol *dpb);
        } db;

        // we create the redis cache. Responsible of freeing
        cache_t *cache;

} db_protocol_t;

// The proxy calls this functions on open and close connection
db_protocol_t *db_protocol_new(size_t              conn_id,
                               proxy_t            *proxy,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev);
void           db_protocol_free(db_protocol_t *dbp);

void db_protocol_new_session(db_protocol_t *dbp, const query_info_t *qi);
void db_protocol_add_server_request(db_protocol_t *dbp,
                                    const char    *stream,
                                    const size_t   n);
