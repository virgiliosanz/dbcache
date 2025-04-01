#pragma once

#include <core/string.h>

#include <dbcache/cache.h>
#include <dbcache/config.h>
#include <dbcache/monitor.h>
#include <dbcache/proxy.h>
#include <dbcache/query.h>

#include <event2/bufferevent.h>

// defined at libevent to 4096
#define BEV_BUFFER_SIZE (4096)

typedef struct db_net {
        int conn_id;
        // Points to proxy, it comes in db_protocol_new
        proxy_s *proxy;
        char     client_ip[INET6_ADDRSTRLEN + 1];
        int      client_port;
        // Points to structs that comes in db_protocol_new
        struct bufferevent *client_bev;
        struct bufferevent *server_bev;

} db_net_s;

typedef struct db_session {
        // requests from server
        dynamic_string_array_s *streams;
        // query info data of current requests session
        query_s *qi;
        // Starting of the session
        clock_t start;
        // end of the session
        clock_t end;

        // Are we in a session
        // bool in_session;

        // if last request from client was replied from cache
        bool                    cached;
        bool                    is_internal_session;
        dynamic_string_array_s *from_cache;

} db_session_s;

typedef struct db db_s;
typedef struct db_impl {
        // DB Brand data and callbacks
        // We are responsible of calling free_db_data at the end...
        void *db_data;
        void (*client_req)(db_s *db, const char *buff, size_t n);
        void (*server_req)(db_s *db, const char *buff, size_t n);
        void (*free_db_data)(db_s *dp);

} db_impl_s;

typedef struct db_lua {
        // Lua Setup
        lua_State      *L;
        conf_callback_s cbs[QUERY_TYPES_N];

} db_lua_s;

typedef struct db {
        db_net_s     net;
        db_session_s session;
        db_impl_s    impl;
        db_lua_s     lua;

        cache_s      *cache;
        monitor_s    *mon;
        redisContext *redis;
} db_s;

// The proxy calls this functions on open and close connection
db_s *db_new(size_t              conn_id,
             proxy_s            *proxy,
             struct bufferevent *client_bev,
             struct bufferevent *server_bev);
void  db_free(db_s *dbp);

void   db_client_request(db_s        *db,
                         const char  *stream,
                         const size_t n,
                         const char  *sql,
                         const char  *params,
                         const bool   is_internal_sql);
void   db_server_request(db_s *db, const char *stream, const size_t n);
double db_session_duration(db_s *db);
