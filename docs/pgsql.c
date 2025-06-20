/**
 * db_postgresql_proxy.c
 *
 * Simple proxy/parser for the PostgreSQL frontend/backend protocol.
 *
 * This code allows extraction and mapping of SQL queries and statement names
 * from PostgreSQL protocol messages, enabling logging, auditing, or manipulation.
 *
 * Protocol summary:
 * - Simple queries are sent via 'Q' (Simple Query) message with the SQL string.
 * - Prepared statements use:
 *   - 'P' (Parse): sends statement name and SQL string.
 *   - 'B' (Bind), 'E' (Execute): reference the statement name (and portal name).
 *   - 'C' (Close): closes a statement or portal (by name/type).
 * - To log all SQL, you must map statement names to queries on Parse,
 *   use the mapping on Execute, and remove on Close.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * Structure mapping statement names to queries.
 */
typedef struct stmt_entry_s {
        char *name; ///< PostgreSQL statement name (may be empty string for unnamed).
        char *query; ///< SQL query text associated to the statement name.
        struct stmt_entry_s *next; ///< Next in the linked list.
} stmt_entry_t;

/**
 * Main proxy/session structure.
 */
typedef struct db_s {
        stmt_entry_t *statements; ///< Linked list of active statements.
        // ... other session/proxy fields ...
} db_s;

/**
 * Adds a prepared statement to the list.
 * @param db      Pointer to the session context.
 * @param name    Statement name (may be empty string for unnamed).
 * @param query   SQL query string.
 */
void db_add_statement(db_s *db, const char *name, const char *query)
{
        stmt_entry_t *entry = malloc(sizeof(stmt_entry_t));
        entry->name         = strdup(name);
        entry->query        = strdup(query);
        entry->next         = db->statements;
        db->statements      = entry;
}

/**
 * Finds the query associated with a statement name.
 * @param db      Pointer to the session context.
 * @param name    Statement name.
 * @return        Associated SQL query or NULL if not found.
 */
const char *db_find_query(db_s *db, const char *name)
{
        stmt_entry_t *entry = db->statements;
        while (entry) {
                if (strcmp(entry->name, name) == 0) return entry->query;
                entry = entry->next;
        }
        return NULL;
}

/**
 * Removes a statement entry (on statement close).
 * @param db      Pointer to the session context.
 * @param name    Statement name.
 */
void db_remove_statement(db_s *db, const char *name)
{
        stmt_entry_t **pp = &db->statements;
        while (*pp) {
                stmt_entry_t *entry = *pp;
                if (strcmp(entry->name, name) == 0) {
                        *pp = entry->next;
                        free(entry->name);
                        free(entry->query);
                        free(entry);
                        return;
                }
                pp = &entry->next;
        }
}

/**
 * Frees the entire statement list.
 * @param db      Pointer to the session context.
 */
void db_free_statements(db_s *db)
{
        stmt_entry_t *entry = db->statements;
        while (entry) {
                stmt_entry_t *next = entry->next;
                free(entry->name);
                free(entry->query);
                free(entry);
                entry = next;
        }
        db->statements = NULL;
}

/**
 * Extracts SQL from a Simple Query ('Q') message.
 * @param data    Packet buffer (excluding type and length).
 * @param n       Buffer length.
 * @return        SQL query string (malloc'd) or NULL if error.
 */
static char *extract_simple_query(const uint8_t *data, size_t n)
{
        if (n < 1) return NULL;
        // SQL string is null-terminated
        size_t len = strnlen((const char *)data, n);
        if (len == n) return NULL;
        char *sql = malloc(len + 1);
        memcpy(sql, data, len);
        sql[len] = '\0';
        return sql;
}

/**
 * Extracts statement name and SQL from a Parse ('P') message.
 * @param data      Packet buffer (excluding type and length).
 * @param n         Buffer length.
 * @param out_name  Output: statement name (malloc'd).
 * @param out_sql   Output: SQL string (malloc'd).
 * @return          1 if found, 0 if error.
 */
static int extract_parse(const uint8_t *data, size_t n, char **out_name,
                         char **out_sql)
{
        size_t off = 0;
        // statement name (null-terminated)
        size_t name_len = strnlen((const char *)data + off, n - off);
        if (off + name_len >= n) return 0;
        char *name = strdup((const char *)data + off);
        off += name_len + 1;
        // SQL string (null-terminated)
        size_t sql_len = strnlen((const char *)data + off, n - off);
        if (off + sql_len >= n) {
                free(name);
                return 0;
        }
        char *sql = strdup((const char *)data + off);
        // Ignore parameter type OIDs for this use case
        *out_name = name;
        *out_sql  = sql;
        return 1;
}

/**
 * Extracts statement or portal name from a Close ('C') message.
 * @param data    Packet buffer (excluding type and length).
 * @param n       Buffer length.
 * @param type    Output: 'S' for statement, 'P' for portal.
 * @return        Name (malloc'd), or NULL if error.
 */
static char *extract_close_name(const uint8_t *data, size_t n, char *type)
{
        if (n < 2) return NULL;
        *type = data[0];
        // name is null-terminated string after type
        size_t len = strnlen((const char *)data + 1, n - 1);
        if (len == n - 1) return NULL;
        char *name = malloc(len + 1);
        memcpy(name, data + 1, len);
        name[len] = '\0';
        return name;
}

/**
 * Logs an event or query.
 * @param prefix   Descriptive text.
 * @param query    SQL string (can be NULL).
 * @param name     Statement/portal name (can be NULL).
 */
static void log_query(const char *prefix, const char *query, const char *name)
{
        if (query)
                printf("%s: %s [name='%s']\n", prefix, query, name ? name : "");
        else
                printf("%s: [name='%s']\n", prefix, name ? name : "");
}

/**
 * Processes a client request.
 * Detects and manages simple queries, parses, executes, and closes.
 * @param db    Pointer to session context.
 * @param type  Message type character.
 * @param buff  Packet buffer (excluding type and length).
 * @param n     Buffer length.
 */
static void _client_req(db_s *db, char type, const char *buff, const size_t n)
{
        const uint8_t *data = (const uint8_t *)buff;

        // 1. Simple Query ('Q')
        if (type == 'Q') {
                char *sql = extract_simple_query(data, n);
                if (sql) {
                        log_query("SIMPLE QUERY", sql, NULL);
                        free(sql);
                }
                return;
        }

        // 2. Parse ('P')
        if (type == 'P') {
                char *name = NULL, *sql = NULL;
                if (extract_parse(data, n, &name, &sql)) {
                        db_add_statement(db, name, sql);
                        log_query("PREPARE STATEMENT", sql, name);
                        free(name);
                        free(sql);
                }
                return;
        }

        // 3. Close ('C')
        if (type == 'C') {
                char  obj_type;
                char *name = extract_close_name(data, n, &obj_type);
                if (name && obj_type == 'S') { // Only remove for statements
                        db_remove_statement(db, name);
                        log_query("CLOSE STATEMENT", NULL, name);
                }
                if (name) free(name);
                return;
        }

        // 4. Bind/Execute ('B'/'E'): could log execution by looking up statement/portal name if desired
        // (For many clients, portal name is empty string and not usually mapped)
}

/**
 * Frees resources on session end.
 */
static void _server_req(db_s *db, const char *buff, const size_t n)
{
        (void)db;
        (void)buff;
        (void)n;
        // Optionally: extract errors, command complete, etc.
}

/*
 * Example usage:
 * int main() {
 *     db_s db = {0};
 *     // On client-to-server packet: _client_req(&db, msgtype, buf, len);
 *     db_free_statements(&db);
 *     return 0;
 * }
 */
