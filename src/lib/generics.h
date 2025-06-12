#pragma once

//
// ---------------------- Global Defines -----------------------
//

// Definimos un límite muy grande para facilitar la lectura completa del socket
// 4 Kb (default in libevent)
#define BEV_BUFFER_SIZE (4096)
// 65 Kb
// #define BEV_BUFFER_SIZE (65536)
// 1 Mb
// #define BEV_BUFFER_SIZE (1048576)
// 0.5 Mb
// #define BEV_BUFFER_SIZE (524288)

// have a look at libevent: buffer.c define EVBUFFER_MAX_READ_DEFAULT
#define PROXY_BUFFER_SIZE BEV_BUFFER_SIZE

// Max size of a xhash key
#define HASH_KEY_SIZE (16)

// Max size of a redis key
#define KEY_MAX_SIZE (256)

// Number of query types
#define QUERY_TYPES_N (9)

// Max url len
#define MAX_URL_PATH (4096)

/**
 * Define the max number of streams that we can process
 * Using this limit, means that the maximun server response can be
 * about 4 Mb = 4096 * 1024
 */
#define MAX_STREAMS (1024)

// Some Error Messages
#define DBC_ERR_NOMEM "Not Enought Memory"
#define DBC_ERR_NULL_PTR "Param is Null... :-?"

// Iniial sizes for dynmic queries and tables array
#define QUERY_INIT_STRING_LEN (512)
#define QUERY_TABLES_INITIAL_LEN (4)
#define QUERY_TABLE_INITIAL_STR_LEN (56)

//
// ---------------------- Global Enums  -----------------------
//
typedef enum database_type {
        CDB_DEBUG = 0,

        CDB_PGSQL,
        CDB_MYSQL,
        CDB_DB2,
        CDB_MMSQL,
        CDB_ORACLE,
} database_type_e;
extern const char *DBC_DB_TO_STRING[];
#define dbc_db_str(e) DBC_DB_TO_STRING[e]

typedef enum query_type {
        QT_UNKNOWN = 0,

        QT_SELECT,
        QT_INSERT,
        QT_UPDATE,
        QT_DELETE,
        QT_CREATE,
        QT_ALTER,
        QT_DROP,
        QT_PROCEDURE,
} query_type_e;
extern const char *QUERY_TYPE_TO_STRING[];
#define query_type_str(e) QUERY_TYPE_TO_STRING[e]
