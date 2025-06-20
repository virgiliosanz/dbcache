#include <ctype.h>
#define DEBUG_HERE

#include <string.h>

#include "db.h"
#include "db/debug.h"
#include "dbg.h"
#include "macros.h"

#define SEP_S "---------------------------%s--------------------------\n"

static void _client_req(db_s *db, const char *buff, const size_t len);
static void _server_req(db_s *db, const char *buff, const size_t len);
static void _strings(const unsigned char *data, size_t data_len, size_t minlen);

/**
 * check if table list is not empty and does not contan reserved tables by
 * postgres
 */
bool debug_alloc(db_s *db)
{
        error_if(db == NULL, error, "protocol struct is empty");

        db->impl.db_data      = 0;
        db->impl.free_db_data = debug_free;
        db->impl.client_req   = _client_req;
        db->impl.server_req   = _server_req;

        return true;

error:
        return false;
}

void debug_free(db_s *db)
{
        UNUSED(db);
        return;
}

static void _client_req(db_s *db, const char *buff, size_t len)
{
        printf(SEP_S, " FROM CLIENT ");
        hexdump(stdout, (uint8_t *)buff, len, 16);
        printf(SEP_S, "   STRINGS   ");
        _strings((unsigned char *)buff, len, 6);
        db_client_request(db, buff, len, NULL, NULL);
}

static void _server_req(db_s *db, const char *buff, size_t len)
{
        printf(SEP_S, " FROM SERVER ");
        hexdump(stdout, (uint8_t *)buff, len, 16);
        db_server_request(db, buff, len);
}

static void _strings(const unsigned char *data, size_t data_len, size_t minlen)
{
        size_t i = 0;
        while (i < data_len) {
                // Buscar inicio de secuencia imprimible
                size_t start = i;
                while (data_len > i && isprint(data[i]))
                        i++;
                size_t seq_len = i - start;
                if (seq_len >= minlen) {
                        // Imprimir la cadena encontrada
                        printf("%.*s\n", (int)seq_len, data + start);
                }
                i++;
        }
}
