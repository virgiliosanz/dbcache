#include <core/dbg.h>
#include <core/memory.h>
#include <ctype.h>
#include <dbcache/cache.h>
#include <dbcache/db.h>
#include <dbcache/db/db2.h>
#include <dbcache/db/mssql.h>
#include <dbcache/db/mysql.h>
#include <dbcache/db/oracle.h>
#include <dbcache/db/pgsql.h>
#include <dbcache/sds.h>
#include <strings.h>
#include <unistd.h>

#define INITIAL_REQUESTS_PER_SESSION (8)

static void fill_db_info(db_protocol_t *dbp, conf_entry_t *cfg);
static void session_free(db_protocol_t *dbp);
static bool session_init(db_protocol_t *dbp);

db_protocol_t *db_protocol_new(conf_entry_t *cfg)
{
    db_protocol_t *dbp   = 0;
    cache_t       *cache = 0;

    cache = cache_new(cfg);
    check_mem(cache);

    dbp = ALLOC_INIT(db_protocol_t,
                     {
                         .cache   = cache,
                         .lua_cbs = &cfg->callbacks,
                         .lua     = cfg->lua,
                         .db_data = 0,
                     });
    check_mem(dbp);

    fill_db_info(dbp, cfg);
    check(
        DB_UNKNOWN == dbp->brand, "db brand '%s' unknown", cfg->proxy.db_name);

    bool r = session_init(dbp);
    check(r, "Error initializing protocol session");

    return dbp;

error:
    db_protocol_free(dbp);
    return NULL;
}

void db_protocol_free(db_protocol_t *dbp)
{
    if (!dbp) return;
    cache_free(dbp->cache);
    session_free(dbp);

    ALLOC_FREE(dbp);
}

// Add request to the session and ensures there is enough room and acts
// accordingly
bool db_request_add(db_protocol_t *dbp, direction_t dir, sds stream)
{
    db_session_t *sess = &dbp->session;

    if (sess->num == sess->capacity) {
        size_t new_capacity = sess->capacity * 2;

        sess->requests =
            realloc(sess->requests, new_capacity * sizeof(db_request_t));
        check_mem(sess->requests);

        for (size_t i = sess->capacity; i < new_capacity; i++) {
            sess->requests[i].dir    = DIRECTION_UNKNOWN;
            sess->requests[i].stream = sdsempty();
            check_mem(sess->requests[i].stream);
        }
        sess->capacity = new_capacity;
    }

    sess->requests[sess->num].dir = dir;
    sess->requests[sess->num].stream =
        sdscatsds(sess->requests[sess->num].stream, stream);

    sess->num++;

    return true;

error:
    return false;
}

// restart the session by set curent num to 0. We do not delete the array to
// reuse in the future.
void db_session_reset(db_protocol_t *dbp) { dbp->session.num = 0; }

sds_array_t *db_strings(db_protocol_t *dpb, sds stream)
{
    sds_array_t *sa          = 0;
    const size_t buffer_size = 256;
    size_t       min_string  = 8;
    char         buffer[buffer_size + 1];
    sds          s = sdsempty();

    sa = sds_array_alloc(8);
    check_mem(sa);

    size_t j  = 0;
    buffer[0] = 0;
    for (size_t i = 0; i < sdslen(stream); i++) {
        if (isprint(stream[i])) {
            buffer[j] = stream[i];
            j++;
            if (j == buffer_size) {
                buffer[buffer_size] = 0;
                sdscat(s, buffer);
                j = 0;
            }
        } else {
            if (sdslen(s) > min_string) {
                sds_array_add(sa, s);
                sdsclear(s);
                buffer[0] = 0;
            }
        }
    }

    sdsfree(s);

    return sa;

error:
    sdsfree(s);
    sds_array_free(sa);
    return NULL;
}

/************************************
 * Helper functions
 ************************************/

static void fill_db_info(db_protocol_t *dbp, conf_entry_t *cfg)
{
    dbp->brand        = DB_UNKNOWN;
    const char *brand = cfg->proxy.db_name;

    if (strcasecmp("db2", brand)) {
        db2_alloc(dbp);

    } else if (strcasecmp("oracle", brand)) {
        oracle_alloc(dbp);

    } else if (strcasecmp("mssql", brand)) {
        mssql_alloc(dbp);

    } else if (strcasecmp("mysql", brand)) {
        mysql_alloc(dbp);

    } else if (strcasecmp("pgsql", brand)) {
        pgsql_alloc(dbp);
    }
}

static bool session_init(db_protocol_t *dbp)
{
    db_session_t *sess = &dbp->session;

    sess->num = 0;

    sess->requests = calloc(INITIAL_REQUESTS_PER_SESSION, sizeof(db_request_t));
    check_mem(sess->requests);

    for (size_t i = 0; i < sess->capacity; i++) {
        sess->requests[i].stream = sdsempty();
        check_mem(sess->requests[i].stream);
    }

    return true;

error:
    return false;
}

static void session_free(db_protocol_t *dbp)
{
    if (!dbp) return;
    if (!dbp->session.requests) return;
    for (size_t i = 0; i < dbp->session.capacity; i++) {
        sdsfree(dbp->session.requests[i].stream);
    }
}
