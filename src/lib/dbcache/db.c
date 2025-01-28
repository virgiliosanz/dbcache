#include "query.h"
#include <core/dbg.h>
#include <core/memory.h>
#include <ctype.h>
#include <dbcache/cache.h>
#include <dbcache/db.h>
#include <dbcache/db/db2.h>
#include <dbcache/db/debug.h>
#include <dbcache/db/mssql.h>
#include <dbcache/db/mysql.h>
#include <dbcache/db/oracle.h>
#include <dbcache/db/pgsql.h>
#include <dbcache/sds.h>
#include <strings.h>
#include <unistd.h>

#define INITIAL_REQUESTS_PER_SESSION (8)

static void fill_db_info(db_protocol_t *dbp, config_t *cfg);
static void session_free(db_session_t *sess);
static bool session_init(db_protocol_t *dbp);

db_protocol_t *db_protocol_new(config_t           *cfg,
                               int                 connection,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev)
{
    db_protocol_t *dbp   = 0;
    cache_t       *cache = 0;

    cache = cache_new(cfg);
    check_mem(cache);

    dbp = ALLOC_INIT(db_protocol_t,
                     {
                         .connection = connection,
                         .cache      = cache,
                         .lua_cbs    = &cfg->callbacks,
                         .lua        = cfg->lua,
                         .db_data    = 0,
                     });
    check_mem(dbp);

    fill_db_info(dbp, cfg);

    dbp->session.qi = query_info_alloc();
    check_mem(dbp->session.qi);

    dbp->session.qi_prev = query_info_alloc();
    check_mem(dbp->session.qi_prev);

    bool r = session_init(dbp);
    check(r, "Error initializing protocol session");

    dbp->client_bev = client_bev;
    dbp->server_bev = server_bev;

    return dbp;

error:
    db_protocol_free(dbp);
    return NULL;
}

void db_protocol_free(db_protocol_t *dbp)
{
    if (!dbp) return;
    cache_free(dbp->cache);
    session_free(&dbp->session);
    if (dbp->free_db_data) dbp->free_db_data(dbp);
    ALLOC_FREE(dbp);
}

// Add request to the session and ensures there is enough room and acts
// accordingly
bool db_request_add(db_protocol_t *dbp, direction_t dir, sds stream)
{
    db_session_t *sess = &dbp->session;

    if (sess->requests_len == sess->requests_capacity) {
        size_t new_capacity = sess->requests_capacity * 2;

        sess->requests =
            realloc(sess->requests, new_capacity * sizeof(db_request_t));
        check_mem(sess->requests);

        for (size_t i = sess->requests_capacity; i < new_capacity; i++) {
            sess->requests[i].dir    = DIRECTION_UNKNOWN;
            sess->requests[i].stream = sdsempty();
            check_mem(sess->requests[i].stream);
        }
        sess->requests_capacity = new_capacity;
    }

    sess->requests[sess->requests_len].dir = dir;
    sess->requests[sess->requests_len].stream =
        sdscatsds(sess->requests[sess->requests_len].stream, stream);

    sess->requests_len++;

    return true;

error:
    return false;
}

// restart the session by set curent num to 0. We do not delete the array to
// reuse in the future.
void db_session_reset(db_protocol_t *dbp) { dbp->session.requests_len = 0; }

/** Try to reutilize the array so lest memory movement in the session */
sds_array_t *db_strings(sds_array_t *strings, const char *stream, size_t n)
{
    size_t min_string = 8;
    char   buffer[BUFFER_SIZE + 1];
    sds    s = sdsempty();

    check(stream, "Stream is empty");
    check(strings, "strings array was not initilized");

    sds_array_reset(strings);

    size_t j  = 0;
    buffer[0] = 0;
    for (size_t i = 0; i < n; i++) {
        if (isprint(stream[i])) {
            buffer[j] = stream[i];
            j++;
            if (j == BUFFER_SIZE) {
                log_warn("found string larger than buffer: %d", BUFFER_SIZE);

                buffer[BUFFER_SIZE] = 0;
                strings             = sds_array_add_s(strings, buffer, j);
                j                   = 0;
                buffer[0]           = 0;
            }
        } else {
            if (j > min_string) {
                buffer[j] = 0;
                /* debug("Add new string: %s", buffer); */
                strings = sds_array_add_s(strings, buffer, j);
            }
            j         = 0;
            buffer[0] = 0;
        }
    }
    if (j > min_string) {
        buffer[j] = 0;
        /* debug("Add new string: %s", buffer); */
        strings = sds_array_add_s(strings, buffer, j);
    }

    return strings;

error:
    sdsfree(s);
    return strings;
}

/************************************
 * Helper functions
 ************************************/

static void fill_db_info(db_protocol_t *dbp, config_t *cfg)
{
    const char *brand = cfg->proxy.db_name;

    if (strcasecmp("db2", brand) == 0) {
        db2_alloc(dbp);

    } else if (strcasecmp("oracle", brand) == 0) {
        oracle_alloc(dbp);

    } else if (strcasecmp("mssql", brand) == 0) {
        mssql_alloc(dbp);

    } else if (strcasecmp("mysql", brand) == 0) {
        mysql_alloc(dbp);

    } else if (strcasecmp("pgsql", brand) == 0) {
        pgsql_alloc(dbp);

    } else {
        debug_alloc(dbp);
    }
}

static bool session_init(db_protocol_t *dbp)
{
    db_session_t *sess = &dbp->session;

    sess->requests_len = 0;

    sess->requests = calloc(INITIAL_REQUESTS_PER_SESSION, sizeof(db_request_t));
    check_mem(sess->requests);

    for (size_t i = 0; i < sess->requests_capacity; i++) {
        sess->requests[i].stream = sdsempty();
        check_mem(sess->requests[i].stream);
    }

    return true;

error:
    return false;
}

static void session_free(db_session_t *sess)
{
    query_info_free(sess->qi);
    query_info_free(sess->qi_prev);

    if (!sess->requests) return;
    for (size_t i = 0; i < sess->requests_capacity; i++) {
        sdsfree(sess->requests[i].stream);
    }
}
