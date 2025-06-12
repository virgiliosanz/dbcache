#define DEBUG_HERE

#include <ctype.h>
#include <string.h>

#include "db.h"
#include "dbg.h"
#include "dstrings.h"
#include "generics.h"
#include "macros.h"
#include "memory.h"
#include "query.h"

#include "db/db2.h"

static const char *INTERNAL_TABLES = "SYSIBM.SYSDUMMY1"
                                     "SYSIBM.SYSDUMMY1"
                                     "";
#define SEP_S \
        "conn: %d --------------------------- %s --------------------------"

typedef struct db2_data {
        query_s *qi;
} db2_data_s;

/**
 * Look fo sql staments in network buffer
 * it looks for: select, insert, update, delete, create, alter and drop
 * returns position on buffer or -1 if nothing found.
 */
static int  _find_sql(const char *buff, size_t len);
static bool _is_internal(const query_s *qi);

static void   _client_req(db_s *db, const char *buff, const size_t n);
static void   _server_req(db_s *db, const char *buff, const size_t n);
static size_t _framing_message_len(db_s *db, const uint8_t *buf,
                                   size_t buf_len);
static size_t _client_startup_message_len(db_s *db, const uint8_t *buf,
                                          size_t buflen);
static size_t _server_startup_message_len(db_s *db, const uint8_t *buf,
                                          size_t buflen);

// ======================= Interface implementation =====================
/**
 * check if table list is not empty and does not contan reserved tables by
 * postgres
 */
bool db2_alloc(db_s *db)
{
        db2_data_s *db2 = 0;

        error_if(db == NULL, error, DBC_ERR_NULL_PTR);
        error_if(db->r == NULL, error, "no object created");

        db2 = ALLOC_INIT(db2_data_s, { .qi = query_alloc() });
        error_if(db2 == NULL, error, "No memory");
        error_if(db2->qi == NULL, error, "No memory");

        db->impl.db_data            = db2;
        db->impl.free_db_data       = db2_free;
        db->impl.client_req         = _client_req;
        db->impl.server_req         = _server_req;
        db->impl.client_message_len = _client_startup_message_len;
        db->impl.server_message_len = _server_startup_message_len;

        return true;

error:
        if (db2) free(db2);
        return false;
}

void db2_free(db_s *db)
{
        error_if(db == NULL, error, "dbp is empty");
        error_if(db->impl.db_data == NULL, error, "db data is empty");

        db2_data_s *db2 = db->impl.db_data;
        query_free(db2->qi);

        ALLOC_FREE(db2);

error:
        return;
}

void _client_req(db_s *db, const char *buff, size_t n)
{
        db2_data_s *pg = db->impl.db_data;
        char        sql[n];
        // const char *sql = 0;

        debug(SEP_S, db->net.conn_id, "FROM CLIENT");
        debug_hexdump((uint8_t *)buff, n, 16);
        debug(SEP_S, db->net.conn_id, "-----------");
        // debug("conn: %d n: %zd", db->net.conn_id, n);

        query_reset(pg->qi);

        // Look for sql in the network stream
        int found = _find_sql(buff, n);
        if (found != -1) {
                strcpy(sql, &buff[found]);
                // sql = &buff[found];
                sql[strlen(&buff[found]) - 1] = 0;

                query_parse(pg->qi, sql, NULL);
                bool    is_db_internal = _is_internal(pg->qi);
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

void _server_req(db_s *db, const char *buff, size_t n)
{
        debug("conn: %d n: %zd", db->net.conn_id, n);
        debug(SEP_S, db->net.conn_id, "FROM SERVER");
        debug_hexdump((uint8_t *)buff, n, 16);
        debug(SEP_S, db->net.conn_id, "-----------");

        db_server_request(db, buff, n);
}

static bool _is_internal(const query_s *qi)
{
        size_t n = dsa_len(qi->tables);
        // if no tables are comming it is an internal call... most probably
        if (n == 0) return true;

        for (size_t i = 0; i < n; i++) {
                debug("table: '%s'", dsa_string_get(qi->tables, i));
                if (strstr(INTERNAL_TABLES, dsa_string_get(qi->tables, i)) !=
                    NULL)
                {
                        return true;
                }
        }
        return false;
}

static int _find_sql(const char *buff, size_t len)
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

// TODO: Framing for DB2 (this example is mean to be for postgresql)
// Framing para el primer mensaje del cliente (StartupMessage o SSLRequest).
size_t _client_startup_message_len(db_s *db, const uint8_t *buf, size_t buflen)
{
        if (buflen < 4) return 0;
        uint32_t len_net;
        memcpy(&len_net, buf, 4);
        uint32_t len = ntohl(len_net);
        if (buflen < len) return 0;

        db->impl.client_message_len = _framing_message_len;
        return len;
}

// Framing para el primer mensaje del servidor (puede ser 'N'/'S' o normal)
size_t _server_startup_message_len(db_s *db, const uint8_t *buf, size_t buflen)
{
        // Respuesta a SSLRequest: 1 byte ('N' o 'S')
        if (buflen >= 1 && (buf[0] == 'N' || buf[0] == 'S')) {
                // Después de esto, el cliente mandará otro StartupMessage
                db->impl.client_message_len = _client_startup_message_len;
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
        db->impl.server_message_len = _framing_message_len;
        return total_len;
}

// Framing estándar para el resto de la sesión (tipo+longitud+payload)
size_t _framing_message_len(db_s *db, const uint8_t *buf, size_t buflen)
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
