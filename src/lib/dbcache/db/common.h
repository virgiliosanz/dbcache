#pragma once

#include <event2/bufferevent.h>

#include <dbcache/cache.h>
#include <dbcache/observability.h>
#include <dbcache/proxy.h>
#include <dbcache/query.h>

typedef struct db_protocol_net {
        int conn_id;
        // Points to proxy, it comes in db_protocol_new
        proxy_s *proxy;
        char     client_ip[INET6_ADDRSTRLEN + 1];
        int      client_port;
        // Points to structs that comes in db_protocol_new
        struct bufferevent *client_bev;
        struct bufferevent *server_bev;

} db_protocol_net_s;

typedef struct db_protocol_session {
        // requests from server
        sds_array_s *streams;
        // query info data of current requests session
        query_info_s *qi;
        // Starting of the session
        clock_t start;
        // end of the session
        clock_t end;

        bool was_cached;

} db_protocol_session_s;

typedef struct db_protocol db_protocol_s;
typedef struct db_protocol_db {
        // pointer to DB_STMTS = list of staments we are interested on
        const char **sql_stmts;

        // DB Brand data and callbacks
        // We are responsible of calling free_db_data at the end...
        void *db_data;
        void (*client_req)(db_protocol_s *dbp, const char *buff, size_t n);
        void (*server_req)(db_protocol_s *dbp, const char *buff, size_t n);
        bool (*valid_tables)(db_protocol_s *dbp, const query_info_s *qi);
        void (*free_db_data)(db_protocol_s *dpb);

} db_protocol_db_s;

typedef struct db_protocol {
        db_protocol_net_s     net;
        db_protocol_session_s session;
        db_protocol_db_s      db;

        cache_s         *cache;
        observability_s *observ;

} db_protocol_s;

// The proxy calls this functions on open and close connection
db_protocol_s *db_protocol_new(size_t              conn_id,
                               proxy_s            *proxy,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev);
void           db_protocol_free(db_protocol_s *dbp);

void   db_protocol_client_request(db_protocol_s *dbp,
                                  const sds      stream,
                                  const bool     sql_found,
                                  const char    *sql,
                                  const char    *params);
void   db_protocol_server_request(db_protocol_s *dbp,
                                  const char    *stream,
                                  const size_t   n);
double db_protocol_session_duration(db_protocol_s *dbp);
