#ifndef DEBUG_HERE
#define DEBUG_HERE
#endif

#include <string.h>

#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/macros.h>
#include <core/memory.h>

#include <proxy/db/debug.h>

#define SEP_S "--------------------------- %s --------------------------"

/**
 * check if table list is not empty and does not contan reserved tables by
 * postgres
 */
bool debug_alloc(db_s *db)
{
        error_if(db == NULL, error, "protocol struct is empty");

        db->impl.db_data      = 0;
        db->impl.free_db_data = debug_free;
        db->impl.client_req   = debug_client_req;
        db->impl.server_req   = debug_server_req;

        return true;

error:
        return false;
}

void debug_free(db_s *db)
{
        UNUSED(db);
        return;
}

void debug_client_req(db_s *db, const char *buff, size_t n)
{
        debug(SEP_S, "FROM CLIENT");
        debug_hexdump((uint8_t *)buff, n, 16);
        debug(SEP_S, "-----------");
        db_client_request(db, buff, n, NULL, NULL);
}

void debug_server_req(db_s *db, const char *buff, size_t n)
{
        debug(SEP_S, "FROM SEER");
        debug_hexdump((uint8_t *)buff, n, 16);
        debug(SEP_S, "-----------");

        db_server_request(db, buff, n);
}
