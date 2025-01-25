#pragma once

#include <dbcache/cache.h>
#include <dbcache/query.h>
#include <dbcache/sds.h>

/** Número máximo de streams seguidos por server */
#define MAX_STREAMS_FROM_SERVER 16

typedef enum db_brand {
    DB_UNKNOWN,
    DB_DB2,
    DB_ORACLE,
    DB_MSSQL,
    DB_MYSQL,
    DB_PGSQL
} db_brand_t;

typedef enum direction {
    DIRECTION_UNKNOWN,
    DIRECTION_SERVER,
    DIRECTION_CLIENT
} direction_t;

typedef struct db_request {
    direction_t dir;
    sds         stream;
} db_request_t;

typedef struct db_session {
    size_t        num;
    size_t        capacity;
    db_request_t *requests;
} db_session_t;

typedef struct db_protocol {
    query_info_t qi;
    db_session_t session;
    cache_t     *cache;
    lua_State   *lua;

    db_brand_t brand;
    void      *db_data;
    bool (*client_req)(struct db_protocol *dbp, sds stream);
    bool (*server_req)(struct db_protocol *dbp, sds stream);
    void (*free_db_data)(struct db_protocol *dpb);
    conf_callbacks_t *lua_cbs;

} db_protocol_t;

db_protocol_t *db_protocol_new(conf_entry_t *cfg);
void           db_protocol_free(db_protocol_t *dbp);

// The next 2 functions are meant to be used by db particularization client_req
// and server_req
bool db_request_add(db_protocol_t *dbp, direction_t dir, sds stream);
void db_session_reset(db_protocol_t *dbp);

// Generic strings from binary network stream
sds_array_t *db_strings(db_protocol_t *dpb, sds stream);
