#pragma once

#include <event2/buffer.h>
#include <event2/bufferevent.h>
#include <event2/event.h>
#include <event2/util.h>

#include <dbcache/cache.h>
#include <dbcache/query.h>
#include <dbcache/sds.h>
#include <netinet/in.h>

/* If the data comes from db server or client */
typedef enum direction {
    DIRECTION_UNKNOWN,
    DIRECTION_SERVER,
    DIRECTION_CLIENT
} direction_t;

typedef struct db_request {
    direction_t dir;
    sds         stream;
} db_request_t;

/** The requests array is reutilized between sessions. It grows as needed */
typedef struct db_session {
    query_info_t *qi_prev;
    query_info_t *qi;

    size_t        requests_len;
    size_t        requests_capacity;
    db_request_t *requests;

} db_session_t;

#define db_current_request(dbp)                                                \
    (dbp)->session.requests[(dbp)->session.requests_len - 1]

typedef struct db_protocol {
    // network info
    int  conn_id;
    char client_ip[INET_ADDRSTRLEN + 1];
    int  client_port;

    struct bufferevent *client_bev;
    struct bufferevent *server_bev;

    // pointer to DB_STMTS = list of staments we are interested on
    const char **sql_stmts;

    // redis cache
    cache_t *cache;

    // Lua Setup
    lua_State       *lua;
    conf_callbacks_t lua_cbs;

    // Communication between sql staments
    db_session_t session;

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
                               config_t           *cfg,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev);
void           db_protocol_free(db_protocol_t *dbp);

/******************************************************************************
 * The next 2 functions are meant to be used by db particularization client_req
 * and server_req
 */

/* This function stores a stream in a list, so we can have the full dialog in a
 * session. I mean a "session" between sql staments from clients
 */
bool db_add_request(db_protocol_t *dbp,
                    direction_t    dir,
                    const char    *buff,
                    size_t         n);

/* This one is used when the db founds a new session, normaly when there is new
 * sql stament from client
 */
void db_session_new(db_protocol_t *dbp, sds sql);

bool db_call_lua_on_prev_stmt(db_protocol_t *dbp);
