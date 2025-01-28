#pragma once

#include <event2/bufferevent.h>

#include <dbcache/cache.h>
#include <dbcache/query.h>
#include <dbcache/sds.h>
#include <netinet/in.h>

#define BUFFER_SIZE (135168)
// Minimun size of string to be considered SQL
#define MIN_STRING (8)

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

typedef struct db_protocol {
    int  conn_id;
    char client_ip[INET_ADDRSTRLEN + 1];
    int  client_port;

    db_session_t session;
    cache_t     *cache;

    lua_State        *lua;
    conf_callbacks_t *lua_cbs;

    struct bufferevent *client_bev;
    struct bufferevent *server_bev;

    void *db_data;
    bool (*client_req)(struct db_protocol *dbp, const char *stream, size_t n);
    bool (*server_req)(struct db_protocol *dbp, const char *stream, size_t n);
    void (*free_db_data)(struct db_protocol *dpb);

} db_protocol_t;

db_protocol_t *db_protocol_new(config_t           *cfg,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev);
void           db_protocol_free(db_protocol_t *dbp);

// The next 2 functions are meant to be used by db particularization client_req
// and server_req
bool db_request_add(db_protocol_t *dbp, direction_t dir, sds stream);
void db_session_reset(db_protocol_t *dbp);

// Generic function to look for strings in binary network stream
sds_array_t *db_strings(sds_array_t *strings, const uint8_t *stream, size_t n);
