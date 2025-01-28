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
#include <stdint.h>
#include <strings.h>
#include <unistd.h>

#define INITIAL_REQUESTS_PER_SESSION (8)

static void fill_db_info(db_protocol_t *dbp, config_t *cfg);
static void session_free(db_session_t *sess);
static bool session_init(db_protocol_t *dbp);

db_protocol_t *db_protocol_new(config_t           *cfg,
                               struct bufferevent *client_bev,
                               struct bufferevent *server_bev)
{
    db_protocol_t *dbp   = 0;
    cache_t       *cache = 0;

    check(cfg, "config object is empty");
    check(client_bev, "client buffer event object is empty");
    check(server_bev, "server buffer event object is empty");

    debug("Creating new cache object");
    cache = cache_new(cfg);
    check_mem(cache);

    debug("Allocating new protocol data");
    dbp = ALLOC_INIT(db_protocol_t,
                     {
                         .cache   = cache,
                         .lua_cbs = &cfg->callbacks,
                         .lua     = cfg->lua,
                         .db_data = 0,
                     });
    check_mem(dbp);

    debug("fill db info into protocol data");
    fill_db_info(dbp, cfg);

    debug("Allocating new query info data");
    dbp->session.qi = query_info_alloc();
    check_mem(dbp->session.qi);

    dbp->session.qi_prev = query_info_alloc();
    check_mem(dbp->session.qi_prev);

    debug("initializing new session init");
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

    debug("Freeing protocol data");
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
sds_array_t *db_strings(sds_array_t *strings, const uint8_t *stream, size_t n)
{
    char buffer[BUFFER_SIZE + 1];

    check(stream, "Stream is empty");
    check(strings, "strings array was not initilized");

    if (n < MIN_STRING) return strings;

    debug("looking for strings. Stream size: %zu", n);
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
            if (j > MIN_STRING) {
                buffer[j] = 0;
                /* debug("Add new string: %s", buffer); */
                strings = sds_array_add_s(strings, buffer, j);
            }
            j         = 0;
            buffer[0] = 0;
        }
    }
    if (j > MIN_STRING) {
        buffer[j] = 0;
        /* debug("Add new string: %s", buffer); */
        strings = sds_array_add_s(strings, buffer, j);
    }
    debug("sds_array_len: %zu - capacity: %zu",
          sds_array_len(strings),
          strings->capacity);

    return strings;

error:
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
    check(dbp, "procol data empty");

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
    debug("Freeing session data");
    query_info_free(sess->qi);
    query_info_free(sess->qi_prev);

    if (!sess->requests) return;
    for (size_t i = 0; i < sess->requests_capacity; i++) {
        sdsfree(sess->requests[i].stream);
    }
}
