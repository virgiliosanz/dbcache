/**
 * db_drda_proxy.c
 *
 * Simple proxy/parser for IBM DB2 DRDA (Distributed Relational Database Architecture).
 *
 * This code allows extraction and association of SQL queries and statement handles
 * from DRDA packets, enabling SQL auditing, logging, or traffic manipulation.
 *
 * Protocol summary:
 * - The client may send a direct query (SQLSTT) or prepare a statement (PRPSQLSTT).
 * - Prepared statements receive a handle; subsequent executions use only the handle.
 * - The handle can be recycled after a CLOSESTT.
 * - Data is sent as EBCDIC or ASCII, and codepoints must be parsed.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * Structure mapping statement handles to queries.
 */
typedef struct stmt_entry_s {
        uint32_t             handle; ///< Prepared statement handle.
        char                *query; ///< Associated SQL query.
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
 * Add a prepared statement to the list.
 * @param db      Pointer to the session context.
 * @param handle  Statement identifier.
 * @param query   Associated SQL query.
 */
void db_add_statement(db_s *db, uint32_t handle, const char *query)
{
        stmt_entry_t *entry = malloc(sizeof(stmt_entry_t));
        entry->handle       = handle;
        entry->query        = strdup(query);
        entry->next         = db->statements;
        db->statements      = entry;
}

/**
 * Find the query associated with a handle.
 * @param db      Pointer to the session context.
 * @param handle  Statement identifier.
 * @return        Associated SQL query or NULL if not found.
 */
const char *db_find_query(db_s *db, uint32_t handle)
{
        stmt_entry_t *entry = db->statements;
        while (entry) {
                if (entry->handle == handle) return entry->query;
                entry = entry->next;
        }
        return NULL;
}

/**
 * Remove a statement entry (on handle close).
 * @param db      Pointer to the session context.
 * @param handle  Statement identifier.
 */
void db_remove_statement(db_s *db, uint32_t handle)
{
        stmt_entry_t **pp = &db->statements;
        while (*pp) {
                stmt_entry_t *entry = *pp;
                if (entry->handle == handle) {
                        *pp = entry->next;
                        free(entry->query);
                        free(entry);
                        return;
                }
                pp = &entry->next;
        }
}

/**
 * Free the entire statement list.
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

// Extraction utilities (big-endian)
static uint16_t get_be16(const uint8_t *b)
{
        return (b[0] << 8) | b[1];
}
static uint32_t get_be32(const uint8_t *b)
{
        return (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3];
}

/**
 * Extract a SQL query from a DRDA packet (simplified).
 * Looks for codepoint SQLSTT (0x2414) and the ASCII query.
 * @param data   Packet buffer.
 * @param n      Buffer length.
 * @return       Extracted SQL query (malloc'd), or NULL if not direct query.
 */
static char *extract_sql_query(const uint8_t *data, size_t n)
{
        size_t offset = 0;
        while (offset + 6 < n) {
                uint16_t len       = get_be16(data + offset);
                uint16_t codepoint = get_be16(data + offset + 2);
                if (codepoint == 0x2414 && len > 4 && offset + len <= n) {
                        uint16_t sql_len = get_be16(data + offset + 4);
                        if (sql_len > 0 && sql_len < len - 6) {
                                char *sql = malloc(sql_len + 1);
                                memcpy(sql, data + offset + 6, sql_len);
                                sql[sql_len] = '\0';
                                return sql;
                        }
                }
                offset += len;
        }
        return NULL;
}

/**
 * Extract a statement handle from a DRDA packet (simplified).
 * @param data   Packet buffer.
 * @param n      Buffer length.
 * @return       Handle, or 0 if not found.
 */
static uint32_t extract_stmt_handle(const uint8_t *data, size_t n)
{
        // Simplified: looks at offset 6
        if (n >= 10) return get_be32(data + 6);
        return 0;
}

/**
 * Log a query or statement event.
 * @param prefix   Descriptive text.
 * @param query    SQL (may be NULL).
 * @param handle   Statement handle.
 */
static void log_query(const char *prefix, const char *query, uint32_t handle)
{
        if (query)
                printf("%s: %s [handle=0x%08x]\n", prefix, query, handle);
        else
                printf("%s: [handle=0x%08x]\n", prefix, handle);
}

/**
 * Process a client request.
 * Extracts, stores, associates, or removes statements depending on DRDA message type.
 */
static void _client_req(db_s *db, const char *buff, const size_t n)
{
        const uint8_t *data = (const uint8_t *)buff;
        // 1. Direct query (SQLSTT)
        char *sql = extract_sql_query(data, n);
        if (sql) {
                log_query("DIRECT QUERY", sql, 0);
                free(sql);
                return;
        }
        // 2. Prepared (PRPSQLSTT/BNDSQLSTT)
        uint32_t handle = extract_stmt_handle(data, n);
        sql             = extract_sql_query(data, n);
        if (handle && sql) {
                db_add_statement(db, handle, sql);
                log_query("PREPARED QUERY", sql, handle);
                free(sql);
                return;
        }
        // 3. Execution by handle
        handle = extract_stmt_handle(data, n);
        if (handle) {
                const char *q = db_find_query(db, handle);
                if (q)
                        log_query("EXECUTING PREPARED QUERY", q, handle);
                else
                        log_query("EXECUTING UNKNOWN QUERY", NULL, handle);
        }
        // 4. Handle close (simplified)
        // If you detect CLOSESTT, call db_remove_statement
}

/**
 * Process a server response (not implemented).
 */
static void _server_req(db_s *db, const char *buff, const size_t n)
{
        (void)db;
        (void)buff;
        (void)n;
        // Optionally: extract error codes, assignments, etc.
}

/*
 * Example usage:
 * int main() {
 *     db_s db = {0};
 *     // receive packets and call _client_req or _server_req ...
 *     db_free_statements(&db);
 *     return 0;
 * }
 */
