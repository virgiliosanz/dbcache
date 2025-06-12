// #define DEBUG_HERE

#include <ctype.h>
#include <string.h>

#include "db.h"
#include "dbg.h"
#include "dstrings.h"
#include "generics.h"
#include "macros.h"
#include "memory.h"
#include "query.h"

#include "db/pgsql.h"

// https://www.postgresql.org/docs/current/catalogs-overview.html
/*
static const char *PG_TABLES =
    "pg_aggregate "    // aggregate functions
    "pg_am "           // relation access methods
    "pg_amop "         // access method operators
    "pg_amproc "       // access method support functions
    "pg_attrdef "      // column default values
    "pg_attribute "    // table columns (“attributes”)
    "pg_authid "       // authorization identifiers (roles)
    "pg_auth_members " // authorization identifier membership relationships
    "pg_cast "         // casts (data type conversions)
    "pg_catalog "
    "pg_class "           // tables, indexes, sequences, views (“relations”)
    "pg_collation "       // collations (locale information)
    "pg_constraint "      // check constraints, unique constraints, primary key
                          // constraints, foreign key constraints
    "pg_conversion "      // encoding conversion information
    "pg_database "        // databases within this database cluster
    "pg_db_role_setting " // per-role and per-database settings
    "pg_default_acl "     // default privileges for object types
    "pg_depend "          // dependencies between database objects
    "pg_description "     // descriptions or comments on database objects
    "pg_enum "            // enum label and value definitions
    "pg_event_trigger "   // event triggers
    "pg_extension "       // installed extensions
    "pg_foreign_data_wrapper " // foreign-data wrapper definitions
    "pg_foreign_server "       // foreign server definitions
    "pg_foreign_table "        // additional foreign table information
    "pg_index "                // additional index information
    "pg_inherits "             // table inheritance hierarchy
    "pg_init_privs "           // object initial privileges
    "pg_language "             // languages for writing functions
    "pg_largeobject "          // data pages for large objects
    "pg_largeobject_metadata " // metadata for large objects
    "pg_namespace "            // schemas
    "pg_opclass "              // access method operator classes
    "pg_operator "             // operators
    "pg_opfamily "             // access method operator families
    "pg_parameter_acl "     // parameters for which privileges have been granted
    "pg_partitioned_table " // information about partition key of tables
    "pg_policy "            // row-security policies
    "pg_proc "              // functions and procedures
    "pg_publication "       // publications for logical replication
    "pg_publication_namespace " // schema to publication mapping
    "pg_publication_rel "       // relation to publication mapping
    "pg_range "                 // information about range types
    "pg_replication_origin "    // registered replication origins
    "pg_rewrite "               // query rewrite rules
    "pg_seclabel "              // security labels on database objects
    "pg_sequence "              // information about sequences
    "pg_shdepend "              // dependencies on shared objects
    "pg_shdescription "         // comments on shared objects
    "pg_shseclabel "            // security labels on shared database objects
    "pg_statistic "             // planner statistics
    "pg_statistic_ext "         // extended planner statistics (definition)
    "pg_statistic_ext_data "    // extended planner statistics (built
                                // statistics)
    "pg_subscription "          // logical replication subscriptions
    "pg_subscription_rel "      // relation state for subscriptions
    "pg_tablespace "            // tablespaces within this database cluster
    "pg_transform "             // transforms (data type to procedural language
                                // conversions)
    "pg_trigger "               // triggers
    "pg_ts_config "             // text search configurations
    "pg_ts_config_map "         // text search configurations' token mappings
    "pg_ts_dict "               // text search dictionaries
    "pg_ts_parser "             // text search parsers
    "pg_ts_template "           // text search templates
    "pg_type "                  // data types
    "pg_user_mapping";          // mappings of users to foreign servers
*/

static const char *PG_TABLES = "pg_type"
                               "pg_namespace"
                               "pg_catalog";
#define SEP_S \
        "conn: %d --------------------------- %s --------------------------"

typedef struct pgsql_data {
        query_s *qi;
} pg_data_s;

/**
 * Look fo sql staments in network buffer
 * it looks for: select, insert, update, delete, create, alter and drop
 * returns position on buffer or -1 if nothing found.
 */
static int  _pgsql_find_sql(const char *buff, size_t len);
static bool _pgsql_is_internal(const query_s *qi);

static void   _pgsql_client_req(db_s *db, const char *buff, const size_t n);
static void   _pgsql_server_req(db_s *db, const char *buff, const size_t n);
static size_t _pgsql_framing_message_len(db_s *db, const uint8_t *buf,
                                         size_t buf_len);
static size_t _pgsql_client_startup_message_len(db_s *db, const uint8_t *buf,
                                                size_t buflen);
static size_t _pgsql_server_startup_message_len(db_s *db, const uint8_t *buf,
                                                size_t buflen);

// ======================= Interface implementation =====================
/**
 * check if table list is not empty and does not contan reserved tables by
 * postgres
 */
bool pgsql_alloc(db_s *db)
{
        pg_data_s *pg = 0;

        error_if(db == NULL, error, DBC_ERR_NULL_PTR);
        error_if(db->r == NULL, error, "no object created");

        pg = ALLOC_INIT(pg_data_s, { .qi = query_alloc() });
        error_if(pg == NULL, error, "No memory");
        error_if(pg->qi == NULL, error, "No memory");

        db->impl.db_data            = pg;
        db->impl.free_db_data       = pgsql_free;
        db->impl.client_req         = _pgsql_client_req;
        db->impl.server_req         = _pgsql_server_req;
        db->impl.client_message_len = _pgsql_client_startup_message_len;
        db->impl.server_message_len = _pgsql_server_startup_message_len;

        return true;

error:
        if (pg) free(pg);
        return false;
}

void pgsql_free(db_s *db)
{
        error_if(db == NULL, error, "dbp is empty");
        error_if(db->impl.db_data == NULL, error, "db data is empty");

        pg_data_s *pg = db->impl.db_data;
        query_free(pg->qi);

        ALLOC_FREE(pg);

error:
        return;
}

void _pgsql_client_req(db_s *db, const char *buff, size_t n)
{
        pg_data_s *pg = db->impl.db_data;
        // char       sql[BEV_BUFFER_SIZE] = { 0 };
        const char *sql = 0;

        // debug(SEP_S, db->net.conn_id, "FROM CLIENT");
        // debug_hexdump((uint8_t *)buff, n, 16);
        // debug(SEP_S, db->net.conn_id, "-----------");
        debug("conn: %d n: %zd", db->net.conn_id, n);

        query_reset(pg->qi);

        // Look for sql in the network stream
        int found = _pgsql_find_sql(buff, n);
        if (found != -1) {
                // strcpy(sql, &buff[found]);
                sql = &buff[found];
                query_parse(pg->qi, sql, NULL);
                bool    is_db_internal = _pgsql_is_internal(pg->qi);
                ssize_t n_tables       = dsa_len(pg->qi->tables);

                if (is_db_internal || !pg->qi->parse_ok || n_tables < 1) {
                        found = -1;
                        query_reset(pg->qi);
                }

                debug("conn: %d Parse OK: %s Internal: %s tables: %zd -> [%s]",
                      db->net.conn_id, pg->qi->parse_ok ? "Y" : "N",
                      is_db_internal ? "Y" : "N", n_tables, sql);
        }

        db_client_request(db, buff, n, (found != -1), pg->qi);
}

void _pgsql_server_req(db_s *db, const char *buff, size_t n)
{
        debug("conn: %d n: %zd", db->net.conn_id, n);
        // debug(SEP_S, db->net.conn_id, "FROM SERVER");
        // debug_hexdump((uint8_t *)buff, n, 16);
        // debug(SEP_S, db->net.conn_id, "-----------");

        db_server_request(db, buff, n);
}

// Framing para el primer mensaje del cliente (StartupMessage o SSLRequest).
size_t _pgsql_client_startup_message_len(db_s *db, const uint8_t *buf,
                                         size_t buflen)
{
        if (buflen < 4) return 0;
        uint32_t len_net;
        memcpy(&len_net, buf, 4);
        uint32_t len = ntohl(len_net);
        if (buflen < len) return 0;

        db->impl.client_message_len = _pgsql_framing_message_len;
        return len;
}

// Framing para el primer mensaje del servidor (puede ser 'N'/'S' o normal)
size_t _pgsql_server_startup_message_len(db_s *db, const uint8_t *buf,
                                         size_t buflen)
{
        // Respuesta a SSLRequest: 1 byte ('N' o 'S')
        if (buflen >= 1 && (buf[0] == 'N' || buf[0] == 'S')) {
                // Después de esto, el cliente mandará otro StartupMessage
                db->impl.client_message_len = _pgsql_client_startup_message_len;
                return 1;
        }
        // Si no es handshake SSL, espera mensaje normal
        if (buflen < 5) return 0;
        uint32_t len_net;
        memcpy(&len_net, buf + 1, 4);
        uint32_t len       = ntohl(len_net);
        size_t   total_len = 1 + len;
        if (buflen < total_len) return 0;
        // Tras el primer mensaje normal, cambia a framing estándar
        db->impl.server_message_len = _pgsql_framing_message_len;
        return total_len;
}

// Framing estándar para el resto de la sesión (tipo+longitud+payload)
size_t _pgsql_framing_message_len(db_s *db, const uint8_t *buf, size_t buflen)
{
        UNUSED(db);
        if (buflen < 5) return 0;
        uint32_t len_net;
        memcpy(&len_net, buf + 1, 4);
        uint32_t len       = ntohl(len_net);
        size_t   total_len = 1 + len;
        if (buflen < total_len) return 0;
        return total_len;
}

static bool _pgsql_is_internal(const query_s *qi)
{
        size_t n = dsa_len(qi->tables);
        // if no tables are comming it is an internal call... most probably
        if (n == 0) return true;

        for (size_t i = 0; i < n; i++) {
                if (strstr(PG_TABLES, dsa_string_get(qi->tables, i)) != NULL) {
                        return true;
                }
        }
        return false;
}

static int _pgsql_find_sql(const char *buff, size_t len)
{
        error_if(!buff, error, DBC_ERR_NULL_PTR);
        const char SQLS[10][18] = {
                { 's', 'e', 'l', 'e', 'c', 't', ' ' },
                { 'i', 'n', 's', 'e', 'r', 't', ' ' },
                { 'u', 'p', 'd', 'a', 't', 'e', ' ' },
                { 'd', 'e', 'l', 'e', 't', 'e', ' ' },
                { 'c', 'r', 'e', 'a', 't', 'e', ' ' },
                { 'a', 'l', 't', 'e', 'r', ' ' },
                { 'd', 'r', 'o', 'p', ' ' },
                { 'b', 'e', 'g', 'i', 'n', ' ', 't', 'r', 'a', 'n', 's', 'a',
                  'c', 't', 'i', 'o', 'n', ';' },
                { 'c', 'o', 'm', 'm', 'i', 't', ';' },
                { 'r', 'o', 'l', 'l', 'b', 'a', 'c', 'k', ';' },
        };

        int i = 0;
        int j = -1;

        int  new_j;
        char c;
        for (size_t pos = 0; pos < len; pos++) {
                new_j = j + 1;
                c     = tolower(buff[pos]);

                if (new_j == 0) {
                        // At the beggining look for the first letter
                        switch (c) {
                        case 's': // select
                                i = 0;
                                j = new_j;
                                break;
                        case 'i': // insert
                                i = 1;
                                j = new_j;
                                break;
                        case 'u': // update
                                i = 2;
                                j = new_j;
                                break;
                        case 'd': // delete / drop
                                i = 3;
                                j = new_j;
                                break;
                        case 'c': // create / commit
                                i = 4;
                                j = new_j;
                                break;
                        case 'a': // alter
                                i = 5;
                                j = new_j;
                                break;
                        case 'b': // begin transaction
                                i = 7;
                                j = new_j;
                                break;
                        case 'r': // rollback
                                i = 9;
                                j = new_j;
                                break;
                        }
                } else {
                        if (i == 3 && j == 0 && (c == 'r')) {
                                // manage the case for drop/delete
                                i = 6;
                                j = 1;
                        } else if (i == 4 && j == 0 && (c == 'o')) {
                                // manage the case for create/commit
                                i = 8;
                                j = 1;
                        } else {
                                // If we are in a particular stmt look for next
                                if (c == SQLS[i][new_j]) {
                                        // If found update position
                                        j = new_j;
                                } else {
                                        // If not reset
                                        i = 0;
                                        j = -1;
                                }

                                // If there is an space we have finished
                                if (j != -1 && SQLS[i][j] == ' ') {
                                        /* return i; */
                                        return pos - j;
                                }
                        }
                }
        }

error:
        return -1;
}
