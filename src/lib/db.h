#pragma once

#include <stdbool.h>

#include <event2/bufferevent.h>
#include <lualib.h>

#include <async.h>
#include <hiredis.h>

#include "generics.h"

#include "config.h"

// Forward declaration to avoid circular inclussion
typedef struct proxy          proxy_s;
typedef struct query          query_s;
typedef struct dynamic_string dynamic_string_s;
typedef struct redis_async    redis_async_s;
typedef struct lua_db_session lua_db_session_s;
typedef struct db             db_s;

typedef struct db_net {
        int  conn_id;
        char ip_addr[INET_ADDRSTRLEN];
        // Points to proxy, it comes in db_protocol_new
        proxy_s *proxy;
        // Points to structs that comes in db_protocol_new
        struct bufferevent *client_bev;
        struct bufferevent *server_bev;

        // This is the data that comes from th client
        dynamic_string_s *stream;
} db_net_s;

// State Machine: Machine definition
//   The different states are defined and implemented as client_request and server_request
typedef struct db_session {
        // requests from server
        dynamic_string_s *server_data;
        // query info data of current requests session
        query_s *qi;
        // Starting of the session
        clock_t start;

        // if last request from client was replied from cache
        bool cached;
} db_session_s;

typedef struct db_impl {
        // DB Brand data and callbacks
        // We are responsible of calling free_db_data at the end...
        void *db_data;
        void (*client_req)(db_s *db, const char *buff, size_t n);
        void (*server_req)(db_s *db, const char *buff, size_t n);
        size_t (*client_message_len)(db_s *db, const uint8_t *buff,
                                     size_t buf_len);
        size_t (*server_message_len)(db_s *db, const uint8_t *buff,
                                     size_t buf_len);
        void (*free_db_data)(db_s *db);

} db_impl_s;

typedef struct db_lua {
        // Lua Setup
        lua_State      *L;
        conf_callback_s cbs[QUERY_TYPES_N];
} db_lua_s;

typedef struct db {
        db_net_s       net;
        db_session_s   session;
        db_impl_s      impl;
        db_lua_s       lua;
        redis_async_s *r;
} db_s;

// The proxy calls this functions on open and close connection
db_s *db_new(proxy_s *proxy, const char *ip_addr,
             struct bufferevent *client_bev, struct bufferevent *server_bev);
void  db_free(db_s *dbp);

void   db_client_request(db_s *db, const char *stream, const size_t n,
                         const bool sql_found, const query_s *qi);
void   db_server_request(db_s *db, const char *stream, const size_t n);
double db_session_duration(db_s *db);
