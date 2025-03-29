#include <string.h>

#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/db/debug.h>

#define SEP_S "--------------------------- %s --------------------------"

// defined at libevent to 4096
#define BEV_BUFFER_SIZE (4096)

/**
 * check if table list is not empty and does not contan reserved tables by
 * postgres
 */
bool debug_alloc(db_s *dbp) {
  error_if(dbp == NULL, error, "protocol struct is empty");

  dbp->impl.db_data = 0;
  dbp->impl.free_db_data = debug_free;
  dbp->impl.client_req = debug_client_req;
  dbp->impl.server_req = debug_server_req;
  dbp->impl.is_cacheable = debug_is_cacheable;

  return true;

error:
  return false;
}

void debug_free(db_s *dbp) {
  UNUSED(dbp);
  return;
}

void debug_client_req(db_s *dbp, const char *buff, size_t n) {
  debug(SEP_S, "FROM CLIENT");
  debug_hexdump((uint8_t *)buff, n, 16);
  debug(SEP_S, "-----------");
  db_client_request(dbp, buff, n, false);
}

void debug_server_req(db_s *dbp, const char *buff, size_t n) {
  debug(SEP_S, "FROM SEER");
  debug_hexdump((uint8_t *)buff, n, 16);
  debug(SEP_S, "-----------");

  db_server_request(dbp, buff, n);
}

bool debug_is_cacheable(db_s *dbp, const query_s *qi) {
  UNUSED(dbp);
  UNUSED(qi);
  return false;
}
