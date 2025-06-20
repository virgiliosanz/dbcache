/**
 * db_mysql_proxy.c
 *
 * Simple proxy/parser for the MySQL client/server protocol.
 *
 * This code allows extraction and mapping of SQL queries and statement IDs
 * from MySQL protocol packets, enabling logging, auditing, or manipulation.
 *
 * Protocol summary:
 * - Direct queries are sent via COM_QUERY (0x03) with the SQL string.
 * - Prepared statements use:
 *   - COM_STMT_PREPARE (0x16): sends the SQL, server replies with a statement ID.
 *   - COM_STMT_EXECUTE (0x17): client uses statement ID, parameters.
 *   - COM_STMT_CLOSE (0x19): client frees the statement ID.
 * - To log all SQL, you must map statement IDs to queries when prepared,
 *   use the mapping on execute, and remove on close.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * Structure mapping statement IDs to queries.
 */
typedef struct stmt_entry_s {
        uint32_t stmt_id; ///< MySQL prepared statement ID.
        char    *query; ///< SQL query text associated to the statement ID.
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
 * @param stmt_id Statement identifier.
 * @param query   SQL query string.
 */
void db_add_statement(db_s *db, uint32_t stmt_id, const char *query)
{
        stmt_entry_t *entry = malloc(sizeof(stmt_entry_t));
        entry->stmt_id      = stmt_id;
        entry->query        = strdup(query);
        entry->next         = db->statements;
        db->statements      = entry;
}

/**
 * Finds the query associated with a statement id.
 * @param db      Pointer to the session context.
 * @param stmt_id Statement identifier.
 * @return        Associated SQL query or NULL if not found.
 */
const char *db_find_query(db_s *db, uint32_t stmt_id)
{
        stmt_entry_t *entry = db->statements;
        while (entry) {
                if (entry->stmt_id == stmt_id) return entry->query;
                entry = entry->next;
        }
        return NULL;
}

/**
 * Removes a statement entry (on statement close/handle recycle).
 * @param db      Pointer to the session context.
 * @param stmt_id Statement identifier.
 */
void db_remove_statement(db_s *db, uint32_t stmt_id)
{
        stmt_entry_t **pp = &db->statements;
        while (*pp) {
                stmt_entry_t *entry = *pp;
                if (entry->stmt_id == stmt_id) {
                        *pp = entry->next;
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
                free(entry->query);
                free(entry);
                entry = next;
        }
        db->statements = NULL;
}

/**
 * Extracts direct SQL from a COM_QUERY packet.
 * @param data    Packet buffer (excluding 4-byte header).
 * @param n       Buffer length.
 * @return        SQL query string (malloc'd) or NULL if not a COM_QUERY.
 */
static char *extract_query(const uint8_t *data, size_t n)
{
        if (n < 1) return NULL;
        if (data[0] != 0x03) return NULL; // COM_QUERY
        // The rest is the SQL string in UTF-8
        char *sql = malloc(n); // enough for null terminator
        memcpy(sql, data + 1, n - 1);
        sql[n - 1] = '\0';
        return sql;
}

/**
 * Extracts query string from a COM_STMT_PREPARE packet.
 * @param data    Packet buffer (excluding 4-byte header).
 * @param n       Buffer length.
 * @return        SQL query string (malloc'd) or NULL if not a COM_STMT_PREPARE.
 */
static char *extract_prepare_query(const uint8_t *data, size_t n)
{
        if (n < 1) return NULL;
        if (data[0] != 0x16) return NULL; // COM_STMT_PREPARE
        // The rest is the SQL string in UTF-8
        char *sql = malloc(n);
        memcpy(sql, data + 1, n - 1);
        sql[n - 1] = '\0';
        return sql;
}

/**
 * Extracts statement id from a COM_STMT_EXECUTE or COM_STMT_CLOSE packet.
 * @param data    Packet buffer (excluding 4-byte header).
 * @param n       Buffer length.
 * @return        Statement id, or 0 if not enough data.
 */
static uint32_t extract_stmt_id(const uint8_t *data, size_t n)
{
        if (n < 5) return 0;
        // COM_STMT_EXECUTE (0x17) or COM_STMT_CLOSE (0x19)
        return data[1] | (data[2] << 8) | (data[3] << 16) | (data[4] << 24);
}

/**
 * Logs an event or query.
 * @param prefix   Descriptive text.
 * @param query    SQL string (can be NULL).
 * @param stmt_id  Statement id.
 */
static void log_query(const char *prefix, const char *query, uint32_t stmt_id)
{
        if (query)
                printf("%s: %s [stmt_id=0x%08x]\n", prefix, query, stmt_id);
        else
                printf("%s: [stmt_id=0x%08x]\n", prefix, stmt_id);
}

/**
 * Processes a client request.
 * Detects and manages direct queries, prepares, executes, and closes.
 * @param db    Pointer to session context.
 * @param buff  Packet buffer (excluding 4-byte header).
 * @param n     Buffer length.
 */
static void _client_req(db_s *db, const char *buff, const size_t n)
{
        const uint8_t *data = (const uint8_t *)buff;

        // 1. Direct query (COM_QUERY)
        char *sql = extract_query(data, n);
        if (sql) {
                log_query("DIRECT QUERY", sql, 0);
                free(sql);
                return;
        }

        // 2. Prepare statement (COM_STMT_PREPARE)
        sql = extract_prepare_query(data, n);
        if (sql) {
                // Must wait for server response to get statement ID (see below)
                log_query("PREPARE REQUEST (will map on server response)", sql,
                          0);
                free(sql);
                return;
        }

        // 3. Execute prepared statement (COM_STMT_EXECUTE)
        if (n > 0 && data[0] == 0x17) {
                uint32_t    stmt_id = extract_stmt_id(data, n);
                const char *q       = db_find_query(db, stmt_id);
                if (q)
                        log_query("EXECUTING PREPARED QUERY", q, stmt_id);
                else
                        log_query("EXECUTING UNKNOWN QUERY", NULL, stmt_id);
                return;
        }

        // 4. Close prepared statement (COM_STMT_CLOSE)
        if (n > 0 && data[0] == 0x19) {
                uint32_t stmt_id = extract_stmt_id(data, n);
                db_remove_statement(db, stmt_id);
                log_query("CLOSE/RECYCLE STMT_ID", NULL, stmt_id);
                return;
        }
}

/**
 * Processes a server response.
 * For COM_STMT_PREPARE, this is where the statement ID is returned and must be mapped to the SQL.
 * You must track SQL for statements being prepared, e.g., by saving it temporarily per connection.
 * @param db        Pointer to session context.
 * @param buff      Packet buffer (excluding 4-byte header).
 * @param n         Buffer length.
 * @param last_sql  Last SQL string sent with COM_STMT_PREPARE (must be managed by caller/proxy).
 */
static void _server_req(db_s *db, const char *buff, const size_t n,
                        const char *last_sql)
{
        const uint8_t *data = (const uint8_t *)buff;
        // COM_STMT_PREPARE_OK: first byte is 0x00, next 4 bytes is statement id
        if (n > 5 && data[0] == 0x00 && last_sql) {
                uint32_t stmt_id = data[1] | (data[2] << 8) | (data[3] << 16) |
                                   (data[4] << 24);
                db_add_statement(db, stmt_id, last_sql);
                log_query("PREPARED STATEMENT CREATED", last_sql, stmt_id);
        }
        // else: handle errors, or result sets, as needed
}

/*
 * Example usage:
 * int main() {
 *     db_s db = {0};
 *     // On client-to-server packet: _client_req(&db, ...);
 *     // On server-to-client packet after prepare: _server_req(&db, ..., last_sql);
 *     db_free_statements(&db);
 *     return 0;
 * }
 */
