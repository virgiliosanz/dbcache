#include <string.h>

#include <core/dbg.h>
#include <core/hexdump.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/db/pgsql.h>

#include <ahocorasick/ahocorasick.h>

static const char *SQL_STMTS[] = {"select ", "insert ", "update ",
                                  "delete ", "create ", "alter ",
                                  "drop ",   "call ",   NULL};

// https://www.postgresql.org/docs/current/catalogs-overview.html
static const char *PG_TABLES[] = {
    "pg_aggregate",    // aggregate functions
    "pg_am",           // relation access methods
    "pg_amop",         // access method operators
    "pg_amproc",       // access method support functions
    "pg_attrdef",      // column default values
    "pg_attribute",    // table columns (“attributes”)
    "pg_authid",       // authorization identifiers (roles)
    "pg_auth_members", // authorization identifier membership relationships
    "pg_cast",         // casts (data type conversions)
    "pg_catalog",
    "pg_class",           // tables, indexes, sequences, views (“relations”)
    "pg_collation",       // collations (locale information)
    "pg_constraint",      // check constraints, unique constraints, primary key
                          // constraints, foreign key constraints
    "pg_conversion",      // encoding conversion information
    "pg_database",        // databases within this database cluster
    "pg_db_role_setting", // per-role and per-database settings
    "pg_default_acl",     // default privileges for object types
    "pg_depend",          // dependencies between database objects
    "pg_description",     // descriptions or comments on database objects
    "pg_enum",            // enum label and value definitions
    "pg_event_trigger",   // event triggers
    "pg_extension",       // installed extensions
    "pg_foreign_data_wrapper", // foreign-data wrapper definitions
    "pg_foreign_server",       // foreign server definitions
    "pg_foreign_table",        // additional foreign table information
    "pg_index",                // additional index information
    "pg_inherits",             // table inheritance hierarchy
    "pg_init_privs",           // object initial privileges
    "pg_language",             // languages for writing functions
    "pg_largeobject",          // data pages for large objects
    "pg_largeobject_metadata", // metadata for large objects
    "pg_namespace",            // schemas
    "pg_opclass",              // access method operator classes
    "pg_operator",             // operators
    "pg_opfamily",             // access method operator families
    "pg_parameter_acl",     // parameters for which privileges have been granted
    "pg_partitioned_table", // information about partition key of tables
    "pg_policy",            // row-security policies
    "pg_proc",              // functions and procedures
    "pg_publication",       // publications for logical replication
    "pg_publication_namespace", // schema to publication mapping
    "pg_publication_rel",       // relation to publication mapping
    "pg_range",                 // information about range types
    "pg_replication_origin",    // registered replication origins
    "pg_rewrite",               // query rewrite rules
    "pg_seclabel",              // security labels on database objects
    "pg_sequence",              // information about sequences
    "pg_shdepend",              // dependencies on shared objects
    "pg_shdescription",         // comments on shared objects
    "pg_shseclabel",            // security labels on shared database objects
    "pg_statistic",             // planner statistics
    "pg_statistic_ext",         // extended planner statistics (definition)
    "pg_statistic_ext_data",    // extended planner statistics (built
                                // statistics)
    "pg_subscription",          // logical replication subscriptions
    "pg_subscription_rel",      // relation state for subscriptions
    "pg_tablespace",            // tablespaces within this database cluster
    "pg_transform",             // transforms (data type to procedural language
                                // conversions)
    "pg_trigger",               // triggers
    "pg_ts_config",             // text search configurations
    "pg_ts_config_map",         // text search configurations' token mappings
    "pg_ts_dict",               // text search dictionaries
    "pg_ts_parser",             // text search parsers
    "pg_ts_template",           // text search templates
    "pg_type",                  // data types
    "pg_user_mapping",          // mappings of users to foreign servers
    NULL};

#define SEP_S "--------------------------- %s --------------------------"

typedef struct pgsql_data {
  bool sql_found;
  bool is_internal;
  char sql[BEV_BUFFER_SIZE];
  size_t sql_len;
  const char *stream;
  struct ahocorasick ac_stmt;
  struct ahocorasick ac_internal;
} pg_data_s;

#define pg_data_reset(data)                                                    \
  (data)->sql_found = false;                                                   \
  (data)->is_internal = false;                                                 \
  (data)->sql[0] = 0

static void pg_ac_stmt_callback(void *arg, struct aho_match_t *m);
static void pg_ac_stmt_init(pg_data_s *pg);
static void pg_ac_internal_callback(void *arg, struct aho_match_t *m);
static void pg_ac_internal_init(pg_data_s *pg);
/**
 * check if table list is not empty and does not contan reserved tables by
 * postgres
 */
bool pgsql_alloc(db_s *db) {
  pg_data_s *pg = 0;

  error_if(db == NULL, error, "protocol struct is empty");
  error_if(db->cache == NULL, error, "no cache object created");

  pg = ALLOC_INIT(pg_data_s,
                  {.sql_found = false, .is_internal = false, .sql_len = 0});
  error_if(pg == NULL, error, "not enough memory");

  db->impl.db_data = pg;
  db->impl.free_db_data = pgsql_free;
  db->impl.client_req = pgsql_client_req;
  db->impl.server_req = pgsql_server_req;

  pg_ac_stmt_init(pg);
  pg_ac_internal_init(pg);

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

  aho_destroy(&pg->ac_stmt);
  aho_destroy(&pg->ac_internal);

  ALLOC_FREE(pg);

error:
  return;
}

void pgsql_client_req(db_s *db, const char *buff, size_t n) {
  pg_data_s *pg = db->impl.db_data;

  debug(SEP_S, "FROM CLIENT");
  debug_hexdump((uint8_t *)buff, n, 16);
  debug(SEP_S, "-----------");

  // Look for sql in the network stream
  pg_data_reset(pg);
  pg->stream = buff;
  aho_findtext(&pg->ac_stmt, buff, n);

  if (pg->sql_found) {
    aho_findtext(&pg->ac_internal, pg->sql, strlen(pg->sql));
  }

  db_client_request(db, buff, n, pg->sql, NULL, pg->is_internal);
}

void pgsql_server_req(db_s *db, const char *buff, size_t n) {
  debug(SEP_S, "FROM SERVER");
  debug_hexdump((uint8_t *)buff, n, 16);
  debug(SEP_S, "-----------");

  db_server_request(db, buff, n);
}

/*
 * ============================================================
 * helper functions
 * ============================================================
 */
static void pg_ac_stmt_callback(void *arg, struct aho_match_t *m) {
  error_if(arg == NULL, error, "no data comming....");

  pg_data_s *pg = (pg_data_s *)arg;
  if (pg->sql_found)
    return;

  pg->sql_found = true;

  // buff will be less than sizeof(data->stream) =
  // BEV_BUFFER_SIZE
  // + 1
  strcpy(pg->sql, &pg->stream[m->pos]);

  debug("[aho_callback] (match id: %d position: %llu "
        "length: %d)\n",
        m->id, m->pos, m->len);
  debug("[aho_callback] SQL: '%s'\n", pg->sql);

error:
  return;
}

static void pg_ac_stmt_init(pg_data_s *pg) {
  error_if(pg == NULL, error, "posatgresql data is empty");

  debug("Creating ahocorasick trie for valid sql staments...");

  aho_init(&pg->ac_stmt);
  for (size_t i = 0; SQL_STMTS[i] != NULL; i++) {
    aho_add_match_text(&pg->ac_stmt, SQL_STMTS[i], strlen(SQL_STMTS[i]));
  }
  aho_create_trie(&pg->ac_stmt);
  aho_register_match_callback(&pg->ac_stmt, pg_ac_stmt_callback, pg);

  return;

error:
  return;
}

static void pg_ac_internal_callback(void *arg, struct aho_match_t *m) {
  UNUSED(m);
  error_if(arg == NULL, error, "no data comming....");

  pg_data_s *pg = (pg_data_s *)arg;
  if (pg->is_internal)
    return;

  debug("Query has internal postgresql tables");
  pg->is_internal = true;

error:
  return;
}

static void pg_ac_internal_init(pg_data_s *pg) {
  error_if(pg == NULL, error, "postgresql data is empty");

  debug("Creating ahocorasick trie for internal tables...");

  aho_init(&pg->ac_internal);
  for (size_t i = 0; PG_TABLES[i] != NULL; i++) {
    aho_add_match_text(&pg->ac_internal, PG_TABLES[i], strlen(PG_TABLES[i]));
  }
  aho_create_trie(&pg->ac_internal);
  aho_register_match_callback(&pg->ac_internal, pg_ac_internal_callback, pg);

  return;

error:
  return;
}
