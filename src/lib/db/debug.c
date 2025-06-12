#define DEBUG_HERE

#include <string.h>

#include "db.h"
#include "db/debug.h"
#include "dbg.h"
#include "macros.h"

#define SEP_S "---------------------------%s--------------------------\n"

void _client_req(db_s *db, const char *buff, const size_t n);
void _server_req(db_s *db, const char *buff, const size_t n);
bool _is_cacheable(db_s *db, const query_s *qi);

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

void _client_req(db_s *db, const char *buff, size_t n)
{
        printf(SEP_S, " FROM CLIENT ");
        hexdump(stdout, (uint8_t *)buff, n, 16);
        db_client_request(db, buff, n, NULL, NULL);
}

void _server_req(db_s *db, const char *buff, size_t n)
{
        printf(SEP_S, " FROM SERVER ");
        hexdump(stdout, (uint8_t *)buff, n, 16);
        db_server_request(db, buff, n);
}
