#include <ctype.h>
#include <string.h>

#include <pg_query.h>
#include <protobuf/pg_query.pb-c.h> // from pg_query
#include <vendor/xxhash/xxhash.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <dbcache/generics.h>

#include <dbcache/query.h>

static const char SQLS[7][7] = {{'s', 'e', 'l', 'e', 'c', 't', ' '},
                                {'i', 'n', 's', 'e', 'r', 't', ' '},
                                {'u', 'p', 'd', 'a', 't', 'e', ' '},
                                {'d', 'e', 'l', 'e', 't', 'e', ' '},
                                {'c', 'r', 'e', 'a', 't', 'e', ' '},
                                {'a', 'l', 't', 'e', 'r', ' '},
                                {'d', 'r', 'o', 'p', ' '}};

static void hash_query(query_s *qi);
static void fingerprint_query(query_s *qi);
static void normalize_query(query_s *qi);
static void query_reset(query_s *qi);
static void fill_type_and_tables(query_s *qi);
static void query_str_cpy(query_s *qi, const char *query);
static void normalized_str_cpy(query_s *qi, const char *normalized);

static void fill_select_tables(query_s *qi, PgQuery__ScanResult *sc);
static void fill_insert_tables(query_s *qi, PgQuery__ScanResult *sc);
static void fill_update_tables(query_s *qi, PgQuery__ScanResult *sc);
static void fill_delete_tables(query_s *qi, PgQuery__ScanResult *sc);
static void fill_create_tables(query_s *qi, PgQuery__ScanResult *sc);
static void fill_alter_tables(query_s *qi, PgQuery__ScanResult *sc);
static void fill_drop_tables(query_s *qi, PgQuery__ScanResult *sc);

void query_parse(query_s *qi, const char *query, const char *params) {
  error_if(qi == NULL, error, DBC_ERR_NULL_PTR);
  error_if(query == NULL, error, DBC_ERR_NULL_PTR);

  query_reset(qi);
  query_str_cpy(qi, query);
  fill_type_and_tables(qi);
  dsa_lower_strings(qi->tables);
  fingerprint_query(qi);
  normalize_query(qi);

  // TODO: Use params to generate the key
  UNUSED(params);
  hash_query(qi);

error:
  return;
}

// TODO: Tener en cuenta la base datos con las queries
query_s *query_alloc(void) {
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
          .tables =
              dsa_alloc(QUERY_TABLES_INITIAL_LEN, QUERY_TABLE_INITIAL_STR_LEN),
      });
  error_if(qi == NULL, error, DBC_ERR_NULL_PTR);
  error_if(qi->key == NULL, error, DBC_ERR_NULL_PTR);
  error_if(qi->normalized == NULL, error, DBC_ERR_NULL_PTR);
  error_if(qi->tables == NULL, error, DBC_ERR_NULL_PTR);

  return qi;

error:
  query_free(qi);
  return NULL;
}

void query_dup(query_s *to, const query_s *from) {
  error_if(!to, error, DBC_ERR_NULL_PTR);
  error_if(!from, error, DBC_ERR_NULL_PTR);

  to->type = from->type;
  query_str_cpy(to, from->query);
  normalized_str_cpy(to, from->normalized);
  dsa_dup(to->tables, from->tables);
  strcpy(to->key, from->key);
  strcpy(to->fingerprint, from->fingerprint);

error:
  return;
}

query_s *query_copy(const query_s *from) {
  query_s *to = 0;
  error_if(!from, error, DBC_ERR_NULL_PTR);

  to = query_alloc();
  error_if(!to, error, DBC_ERR_NOMEM);

  query_dup(to, from);
error:
  return to;
}

void query_free(query_s *qi) {
  if (!qi)
    return;
  ALLOC_FREE(qi->query);
  ALLOC_FREE(qi->normalized);
  dsa_free(qi->tables);
  ALLOC_FREE(qi);
}

int query_find_sql(const char *buff, size_t len) {
  error_if(!buff, error, DBC_ERR_NULL_PTR);

  int i = 0;
  int j = -1;

  int new_j;
  char c;
  for (size_t pos = 0; pos < len; pos++) {
    new_j = j + 1;
    c = tolower(buff[pos]);

    // debug("i: %d j: %d pos: %c", i, j, c);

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
      case 'c': // create
        i = 4;
        j = new_j;
        break;
      case 'a': // alter
        i = 5;
        j = new_j;
        break;
      }
    } else {
      // manage the case for drop/delete
      if (i == 3 && j == 0 && (c == 'r')) {
        i = 6;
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

/*************************************
 * helper functions
 */

static void query_reset(query_s *qi) {
  error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

  qi->type = QT_UNKNOWN;
  qi->key[0] = 0;
  qi->fingerprint[0] = 0;
  qi->query[0] = 0;
  qi->normalized[0] = 0;
  dsa_reset(qi->tables);

error:
  return;
}

static void hash_query(query_s *qi) {
  error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

  XXH64_hash_t hash = XXH3_64bits(qi->query, strlen(qi->query));
  snprintf(qi->key, HASH_KEY_SIZE + 1, "%016lX", hash);

error:
  return;
}

static void fingerprint_query(query_s *qi) {
  PgQueryFingerprintResult result = {0};
  error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

  result = pg_query_fingerprint(qi->query);

  if (result.error) {
    trace("Error getting fingerprint: %s at %d on: %s", result.error->message,
          result.error->cursorpos, qi->query);
    goto error;
  }

  strncpy(qi->fingerprint, result.fingerprint_str, HASH_KEY_SIZE);
  qi->fingerprint[HASH_KEY_SIZE] = 0;

error:
  pg_query_free_fingerprint_result(result);
  return;
}

static void normalize_query(query_s *qi) {
  PgQueryNormalizeResult result = {0};
  error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

  result = pg_query_normalize(qi->query);
  if (result.error) {
    trace("error normalizing query: %s at %d on %s", result.error->message,
          result.error->cursorpos, qi->query);

    goto error;
  }

  normalized_str_cpy(qi, result.normalized_query);

error:
  pg_query_free_normalize_result(result);
  return;
}

static void fill_type_and_tables(query_s *qi) {
  PgQueryScanResult result = {0};

  PgQuery__ScanResult *scan_result;
  const ProtobufCEnumValue *kind;

  error_if(qi == NULL, error, DBC_ERR_NULL_PTR);

  result = pg_query_scan(qi->query);
  if (result.error) {
    debug("Error parsing: '%s' on\n %s", qi->query, result.error->message);
    qi->type = QT_UNKNOWN;
    goto error;
  }

  scan_result = pg_query__scan_result__unpack(NULL, result.pbuf.len,
                                              (void *)result.pbuf.data);
  if (!scan_result) {
    debug("Error unpacking scan_result for: %s", qi->query);
    qi->type = QT_UNKNOWN;
    goto error;
  }

  kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                              scan_result->tokens[0]->token);

  switch (kind->value) {
  case 651:
    qi->type = QT_SELECT;
    fill_select_tables(qi, scan_result);
    break;
  case 473:
    qi->type = QT_INSERT;
    fill_insert_tables(qi, scan_result);
    break;
  case 726:
    qi->type = QT_UPDATE;
    fill_update_tables(qi, scan_result);
    break;
  case 382:
    qi->type = QT_DELETE;
    fill_delete_tables(qi, scan_result);
    break;
  case 356:
    qi->type = QT_CREATE;
    fill_create_tables(qi, scan_result);
    break;
  case 288:
    qi->type = QT_ALTER;
    fill_alter_tables(qi, scan_result);
    break;
  case 397:
    qi->type = QT_DROP;
    fill_drop_tables(qi, scan_result);
    break;
  case 318:
    qi->type = QT_PROCEDURE;
    break;
  default:
    // unknown
    qi->type = QT_UNKNOWN;
    break;
  }

  pg_query__scan_result__free_unpacked(scan_result, NULL);
  pg_query_free_scan_result(result);
  return;

error:
  pg_query_free_scan_result(result);

  return;
}

static void fill_select_tables(query_s *qi, PgQuery__ScanResult *sc) {
  PgQuery__ScanToken *token;
  const ProtobufCEnumValue *kind;
  int prev_kind = 0;

  for (size_t i = 1; i < sc->n_tokens; i++) {

    token = sc->tokens[i];
    kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                                token->token);

    if (prev_kind == 434 || prev_kind == 484) { // JOIN || FROM
      dsa_push(qi->tables, &qi->query[token->start], token->end - token->start);
    }
    /* debug("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d) ]", */
    /*       token->end - token->start, &(qi->query[token->start]),
     * token->start, */
    /*       token->end, kind->name, kind->value); */
    prev_kind = kind->value;
  }
}

static void fill_insert_tables(query_s *qi, PgQuery__ScanResult *sc) {
  PgQuery__ScanToken *token;
  const ProtobufCEnumValue *kind;
  int prev_kind = 0;

  for (size_t i = 1; i < sc->n_tokens; i++) {

    token = sc->tokens[i];
    kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                                token->token);

    if (prev_kind == 479) { // INTO
      dsa_push(qi->tables, &qi->query[token->start], token->end - token->start);
      return; // only one table per stmt..
    }
    /* debug("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d) ]", */
    /*       token->end - token->start, &(qi->query[token->start]),
     * token->start, */
    /*       token->end, kind->name, kind->value); */
    prev_kind = kind->value;
  }
}

static void fill_update_tables(query_s *qi, PgQuery__ScanResult *sc) {
  PgQuery__ScanToken *token;
  const ProtobufCEnumValue *kind;
  int prev_kind = 0;

  for (size_t i = 1; i < sc->n_tokens; i++) {

    token = sc->tokens[i];
    kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                                token->token);

    if (prev_kind == 726) { // UPDATE
      dsa_push(qi->tables, &qi->query[token->start], token->end - token->start);
      return; // only one table per stmt..
    }
    /* debug("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d) ]", */
    /*       token->end - token->start, &(qi->query[token->start]),
     * token->start, */
    /*       token->end, kind->name, kind->value); */
    prev_kind = kind->value;
  }
}
static void fill_delete_tables(query_s *qi, PgQuery__ScanResult *sc) {
  PgQuery__ScanToken *token;
  const ProtobufCEnumValue *kind;
  int prev_kind = 0;

  for (size_t i = 1; i < sc->n_tokens; i++) {

    token = sc->tokens[i];
    kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                                token->token);

    if (prev_kind == 434) { // FROM
      dsa_push(qi->tables, &qi->query[token->start], token->end - token->start);
      return; // only one table per stmt
    }
    /* debug("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d) ]", */
    /*       token->end - token->start, &(qi->query[token->start]),
     * token->start, */
    /*       token->end, kind->name, kind->value); */
    prev_kind = kind->value;
  }
}
static void fill_create_tables(query_s *qi, PgQuery__ScanResult *sc) {

  PgQuery__ScanToken *token;
  const ProtobufCEnumValue *kind;
  int prev_kind = 0;

  for (size_t i = 1; i < sc->n_tokens; i++) {

    token = sc->tokens[i];
    kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                                token->token);

    if (prev_kind == 690) { // TABLE
      dsa_push(qi->tables, &qi->query[token->start], token->end - token->start);
      return; // only one table per stmt..
    }
    /* debug("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d) ]", */
    /*       token->end - token->start, &(qi->query[token->start]),
     * token->start, */
    /*       token->end, kind->name, kind->value); */
    prev_kind = kind->value;
  }
}
static void fill_alter_tables(query_s *qi, PgQuery__ScanResult *sc) {
  PgQuery__ScanToken *token;
  const ProtobufCEnumValue *kind;
  int prev_kind = 0;

  for (size_t i = 1; i < sc->n_tokens; i++) {

    token = sc->tokens[i];
    kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                                token->token);

    if (prev_kind == 690) { // TABLE
      dsa_push(qi->tables, &qi->query[token->start], token->end - token->start);
      return; // only one table per stmt..
    }
    /* debug("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d) ]", */
    /*       token->end - token->start, &(qi->query[token->start]),
     * token->start, */
    /*       token->end, kind->name, kind->value); */
    prev_kind = kind->value;
  }
}
static void fill_drop_tables(query_s *qi, PgQuery__ScanResult *sc) {
  PgQuery__ScanToken *token;
  const ProtobufCEnumValue *kind;
  int prev_kind = 0;

  for (size_t i = 1; i < sc->n_tokens; i++) {

    token = sc->tokens[i];
    kind = protobuf_c_enum_descriptor_get_value(&pg_query__token__descriptor,
                                                token->token);

    if (prev_kind == 690) { // TABLE
      dsa_push(qi->tables, &qi->query[token->start], token->end - token->start);
      return; // only one table per stmt..
    }
    /* debug("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d) ]", */
    /*       token->end - token->start, &(qi->query[token->start]),
     * token->start, */
    /*       token->end, kind->name, kind->value); */
    prev_kind = kind->value;
  }
}

static void query_str_cpy(query_s *qi, const char *query) {
  error_if(!query, error, DBC_ERR_NULL_PTR);

  size_t len = strlen(query);
  if (len >= qi->query_len) {
    size_t new_len = qi->query_len * 2;
    new_len = (len > new_len) ? len : new_len;

    qi->query = realloc(qi->query, (new_len + 1) * sizeof(char));
    error_if(!qi->query, error, DBC_ERR_NOMEM);

    qi->query_len = new_len;
  }
  strcpy(qi->query, query);

error:
  return;
}

static void normalized_str_cpy(query_s *qi, const char *normalized) {
  error_if(!normalized, error, DBC_ERR_NULL_PTR);

  size_t len = strlen(normalized);
  if (len >= qi->normalized_len) {
    size_t new_len = qi->normalized_len * 2;
    new_len = (len > new_len) ? len : new_len;

    qi->normalized = realloc(qi->normalized, (new_len + 1) * sizeof(char));
    error_if(!qi->normalized, error, DBC_ERR_NOMEM);

    qi->normalized_len = new_len;
  }
  strcpy(qi->normalized, normalized);

error:
  return;
}
