
#define _GNU_SOURCE
#include <string.h>

#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/db/pgsql.h>

// https://www.postgresql.org/docs/current/catalogs-overview.html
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

#define SEP_S "--------------------------- %s --------------------------"

typedef struct pgsql_data {
  query_s *qi;
} pg_data_s;

// ======================= Interface implementation =====================
/**
 * check if table list is not empty and does not contan reserved tables by
 * postgres
 */
bool pgsql_alloc(db_s *db) {
  pg_data_s *pg = 0;

  error_if(db == NULL, error, "protocol struct is empty");
  error_if(db->cache == NULL, error, "no cache object created");

  pg = ALLOC_INIT(pg_data_s, {.qi = query_alloc()});
  error_if(pg == NULL, error, "No memory");
  error_if(pg->qi == NULL, error, "No memory");

  db->impl.db_data = pg;
  db->impl.free_db_data = pgsql_free;
  db->impl.client_req = pgsql_client_req;
  db->impl.server_req = pgsql_server_req;
  db->impl.is_internal = pgsql_is_internal;

  return true;

error:
  if (pg)
    free(pg);
  return false;
}

void pgsql_free(db_s *db) {
  error_if(db == NULL, error, "dbp is empty");
  error_if(db->impl.db_data == NULL, error, "db data is empty");

  pg_data_s *pg = db->impl.db_data;
  query_free(pg->qi);

  ALLOC_FREE(pg);

error:
  return;
}

void pgsql_client_req(db_s *db, const char *buff, size_t n) {
  pg_data_s *pg = db->impl.db_data;
  char sql[BEV_BUFFER_SIZE] = {0};

  debug(SEP_S, "FROM CLIENT");
  debug_hexdump((uint8_t *)buff, n, 16);
  debug(SEP_S, "-----------");

  // Look for sql in the network stream
  int found = query_find_sql(buff, n);
  if (found != -1) {
    strcpy(sql, &buff[found]);
    query_parse(pg->qi, sql, NULL);
  }

  db_client_request(db, buff, n, (found != -1), pg->qi);
}

void pgsql_server_req(db_s *db, const char *buff, size_t n) {
  debug(SEP_S, "FROM SERVER");
  debug_hexdump((uint8_t *)buff, n, 16);
  debug(SEP_S, "-----------");

  db_server_request(db, buff, n);
}

bool pgsql_is_internal(const query_s *qi) {
  size_t n = dsa_len(qi->tables);
  // if no tables are comming it is an internal call... most probably
  if (n == 0)
    return true;

  for (size_t i = 0; i < dsa_len(qi->tables); i++) {
    if (strstr(PG_TABLES, dsa_string_get(qi->tables, i)) != NULL) {
      return true;
    }
  }
  return false;
}
