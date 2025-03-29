#include <string.h>

#include <jsmn.h>
#include <pg_query.h>
#include <vendor/xxhash/xxhash.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/query.h>

/* #define MAX_JSON_TOKENS 8192 */
#define MAX_JSON_TOKENS 16384
#define MAX_TOKEN_LEN (256)
#define TABLES_INIT_SIZE (4)
#define TABLE_STR_INIT_LEN (56)

const char *QUERY_TYPE_TO_STRING[] = {"unknown", "select", "insert",
                                      "update",  "delete", "create",
                                      "alter",   "drop",   "procedure"};

#define QI_NULL_ERR "query_info is null"
#define QUERY_INIT_STRING_LEN (512)

static void hash_query(query_s *qi);
static void fingerprint_query(query_s *qi);
static void normalize_query(query_s *qi);
static void query_info_reset(query_s *qi);
static void fill_type_and_tables(query_s *qi);
static void query_cpy(query_s *qi, const char *query);
static void normalized_cpy(query_s *qi, const char *normalized);

void query_parse(query_s *qi, const char *query, const char *params) {
  error_if(qi == NULL, error, QI_NULL_ERR);
  error_if(query == NULL, error, "query is empty");

  query_info_reset(qi);
  query_cpy(qi, query);
  fill_type_and_tables(qi);
  fingerprint_query(qi);
  normalize_query(qi);

  // TODO: Use params to generate the key
  UNUSED(params);
  hash_query(qi);

error:
  return;
}

query_s *query_info_alloc(void) {
  query_s *qi = ALLOC_INIT(
      query_s,
      {
          .type = QT_UNKNOWN,
          .query = calloc(QUERY_INIT_STRING_LEN + 1, sizeof(char *)),
          .query_len = QUERY_INIT_STRING_LEN,
          .normalized = calloc(QUERY_INIT_STRING_LEN + 1, sizeof(char *)),
          .normalized_len = QUERY_INIT_STRING_LEN,
          .key[0] = 0,
          .fingerprint[0] = 0,
          .tables = string_stack_alloc(TABLES_INIT_SIZE, TABLE_STR_INIT_LEN),
      });
  error_if(qi == NULL, error, "empty");
  error_if(qi->key == NULL, error, "empty");
  error_if(qi->normalized == NULL, error, "empty");
  error_if(qi->tables == NULL, error, "empty");

  return qi;

error:
  query_info_free(qi);
  return NULL;
}

void query_info_dup(query_s *to, const query_s *from) {
  error_if(!to, error, "query info 'to' not initialized");
  error_if(!from, error, "query info 'from' is empty");

  to->type = from->type;
  query_cpy(to, from->query);
  normalized_cpy(to, from->normalized);
  string_stack_dup(to->tables, from->tables);
  strcpy(to->key, from->key);
  strcpy(to->fingerprint, from->fingerprint);

error:
  return;
}

query_s *query_info_copy(const query_s *from) {
  query_s *to = 0;
  error_if(!from, error, "cannot copy from empty query_info");

  to = query_info_alloc();
  error_if(!to, error, "No memory");

  query_info_dup(to, from);
error:
  return to;
}

void query_info_free(query_s *qi) {
  if (!qi)
    return;
  ALLOC_FREE(qi->query);
  ALLOC_FREE(qi->normalized);
  string_stack_free(qi->tables);
  ALLOC_FREE(qi);
}

/*************************************
 * helper functions
 */

static void query_info_reset(query_s *qi) {
  error_if(qi == NULL, error, QI_NULL_ERR);

  qi->type = QT_UNKNOWN;
  qi->key[0] = 0;
  qi->fingerprint[0] = 0;
  qi->query[0] = 0;
  qi->normalized[0] = 0;
  string_stack_reset(qi->tables);

error:
  return;
}

static void hash_query(query_s *qi) {
  error_if(qi == NULL, error, QI_NULL_ERR);

  XXH64_hash_t hash = XXH3_64bits(qi->query, strlen(qi->query));
  snprintf(qi->key, HASH_KEY_SIZE + 1, "%016lX", hash);

error:
  return;
}

static void fingerprint_query(query_s *qi) {
  PgQueryFingerprintResult result = {0};
  error_if(qi == NULL, error, QI_NULL_ERR);

  result = pg_query_fingerprint(qi->query);

  error_if(result.error, error, "Error getting fingerprint: %s at %d on: %s",
           result.error->message, result.error->cursorpos, qi->query);

  strncpy(qi->fingerprint, result.fingerprint_str, HASH_KEY_SIZE);
  qi->fingerprint[HASH_KEY_SIZE] = 0;

error:
  pg_query_free_fingerprint_result(result);
  return;
}

static void normalize_query(query_s *qi) {
  PgQueryNormalizeResult result = {0};
  error_if(qi == NULL, error, QI_NULL_ERR);

  result = pg_query_normalize(qi->query);
  error_if(result.error, error, "error normalizing query: %s at %d on %s",
           result.error->message, result.error->cursorpos, qi->query);

  normalized_cpy(qi, result.normalized_query);

error:
  pg_query_free_normalize_result(result);
  return;
}

static void fill_type_and_tables(query_s *qi) {
  jsmntok_t t[MAX_JSON_TOKENS];
  jsmn_parser parser = {0};
  bool found_stmt = false;
  PgQueryParseResult result = {0};

  error_if(qi == NULL, error, QI_NULL_ERR);

  string_stack_reset(qi->tables);

  debug("Parsing: \n%s", qi->query);

  result = pg_query_parse(qi->query);
  error_if(result.error, error, "error: %s at %d on %s", result.error->message,
           result.error->cursorpos, qi->query);

  size_t len = strlen(result.parse_tree);

  jsmn_init(&parser);
  int n = jsmn_parse(&parser, result.parse_tree, len, NULL, 0);
  error_if(n > MAX_JSON_TOKENS, error, "The query has more than %d tokens = %d",
           MAX_JSON_TOKENS, n);
  jsmn_init(&parser);
  jsmn_parse(&parser, result.parse_tree, len, t, n);

  jsmntok_t curr_at;
  jsmntok_t prev_at;
  char val[MAX_TOKEN_LEN + 1];
  char key[MAX_TOKEN_LEN + 1];
  for (int i = 1; i < n; i++) {
    prev_at = t[i - 1];
    curr_at = t[i];

    len = curr_at.end - curr_at.start;
    len = len > MAX_TOKEN_LEN ? MAX_TOKEN_LEN : len;
    strncpy(val, &result.parse_tree[curr_at.start], len);
    val[len] = 0;

    len = prev_at.end - prev_at.start;
    len = len > MAX_TOKEN_LEN ? MAX_TOKEN_LEN : len;
    strncpy(key, &result.parse_tree[prev_at.start], len);
    val[len] = 0;
    /* trace("prev: %s curr: %s", key, val); */

    if (JSMN_STRING == curr_at.type) {

      if (JSMN_STRING == prev_at.type) {
        // relname for every case, sval for drop table
        len = curr_at.end - curr_at.start;
        len = len > MAX_TOKEN_LEN ? MAX_TOKEN_LEN : len;

        if (strncmp(key, "relname", 7) == 0) {
          strncpy(val, &result.parse_tree[curr_at.start], len);
          val[len] = 0;
          debug("table: %s", val);
          string_lower(val);
          string_stack_push(qi->tables, val);
        }
        if (qi->type == QT_DROP && strncmp(key, "sval", 4) == 0) {
          strncpy(val, &result.parse_tree[curr_at.start], len);
          val[len] = 0;
          debug("table: %s", val);
          string_lower(val);
          string_stack_push(qi->tables, val);
        }
      }

      if (!found_stmt) {
        if (strncmp(val, "SelectStmt", 10) == 0) {
          qi->type = QT_SELECT;
          found_stmt = true;
        } else if (strncmp(val, "InsertStmt", 10) == 0) {
          qi->type = QT_INSERT;
          found_stmt = true;
        } else if (strncmp(val, "UpdateStmt", 10) == 0) {
          qi->type = QT_UPDATE;
          found_stmt = true;
        } else if (strncmp(val, "DeleteStmt", 10) == 0) {
          qi->type = QT_DELETE;
          found_stmt = true;
        } else if (strncmp(val, "CreateStmt", 10) == 0) {
          qi->type = QT_CREATE;
          found_stmt = true;
        } else if (strncmp(val, "DropStmt", 8) == 0) {
          qi->type = QT_DROP;
          found_stmt = true;
        } else if (strncmp(val, "AlterTableStmt", 14) == 0) {
          qi->type = QT_ALTER;
          found_stmt = true;
        } else if (strncmp(val, "CallStmt", 8) == 0) {
          qi->type = QT_PROCEDURE;
          found_stmt = true;
        }
      }
    }
  }

error:

  pg_query_free_parse_result(result);
  return;
}

static void query_cpy(query_s *qi, const char *query) {
  error_if(!query, error, "query empty!");

  size_t len = strlen(query);
  if (len >= qi->query_len) {
    size_t new_len = qi->query_len * 2;
    new_len = (len > new_len) ? len : new_len;

    qi->query = realloc(qi->query, (new_len + 1) * sizeof(char));
    error_if(!qi->query, error, "no memory");

    qi->query_len = new_len;
  }
  strcpy(qi->query, query);

error:
  return;
}

static void normalized_cpy(query_s *qi, const char *normalized) {
  error_if(!normalized, error, "normalized empty!");

  size_t len = strlen(normalized);
  if (len >= qi->normalized_len) {
    size_t new_len = qi->normalized_len * 2;
    new_len = (len > new_len) ? len : new_len;

    qi->normalized = realloc(qi->normalized, (new_len + 1) * sizeof(char));
    error_if(!qi->normalized, error, "no memory");

    qi->normalized_len = new_len;
  }
  strcpy(qi->normalized, normalized);

error:
  return;
}
