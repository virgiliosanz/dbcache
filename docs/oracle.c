/**
 * db_oracle_proxy.c
 *
 * Simple proxy/parser for Oracle TNS/OCI/TTC protocol.
 *
 * This code allows extraction and association of SQL queries and statement IDs
 * from TNS packets, enabling SQL auditing, logging, or traffic manipulation.
 *
 * Protocol summary:
 * - The client sends a TNS DATA packet with a TTC "parse" (opcode 0x03) containing the SQL query.
 * - The server responds with a statement ID (handle).
 * - Subsequent executions use only the statement ID.
 * - When the cursor is closed ("close cursor", opcode 0x08), the handle is freed and may be reused.
 *
 * This code maintains a handle <-> query map and cleans it up as needed.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * Structure mapping statement IDs to queries.
 */
typedef struct stmt_entry_s {
        uint32_t             stmt_id; ///< Oracle statement/cursor identifier.
        char                *query; ///< SQL query associated with the id.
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
 * @param stmt_id Statement identifier.
 * @param query   Associated SQL query.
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
 * Find the query associated with a statement id.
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
 * Remove a statement entry (on cursor close/handle recycle).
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

#define TNS_HDR_LEN 8
#define TNS_TYPE_DATA 6

/**
 * Extract SQL and statement id from an Oracle TNS/TTC "parse" packet.
 * @param data        Packet buffer.
 * @param n           Buffer length.
 * @param out_stmt_id Output: statement id.
 * @return            Extracted SQL query (malloc'd) or NULL if not a parse.
 */
static char *extract_sql_from_ttc_parse(const uint8_t *data, size_t n,
                                        uint32_t *out_stmt_id)
{
        if (n < TNS_HDR_LEN + 1) return NULL;
        uint8_t tns_type = data[4];
        if (tns_type != TNS_TYPE_DATA) return NULL;
        size_t ttc = TNS_HDR_LEN;
        if (ttc >= n) return NULL;
        if (data[ttc] != 0x03) return NULL; // 0x03 = Parse
        if (ttc + 3 >= n) return NULL;
        uint16_t stmt_id = get_be16(data + ttc + 1);
        if (out_stmt_id) *out_stmt_id = stmt_id;
        size_t sql_offset = ttc + 3;
        while (sql_offset + 2 < n) {
                uint16_t sql_len = get_be16(data + sql_offset);
                if (sql_len > 5 && sql_len < 4096 &&
                    sql_offset + 2 + sql_len <= n)
                {
                        char *sql = malloc(sql_len + 1);
                        memcpy(sql, data + sql_offset + 2, sql_len);
                        sql[sql_len] = '\0';
                        return sql;
                }
                sql_offset++;
        }
        return NULL;
}

/**
 * Extract statement id from an "execute" TTC packet.
 * @param data  Packet buffer.
 * @param n     Buffer length.
 * @return      Statement id, or 0 if not found.
 */
static uint32_t extract_stmtid_from_ttc_execute(const uint8_t *data, size_t n)
{
        if (n < TNS_HDR_LEN + 3) return 0;
        uint8_t tns_type = data[4];
        if (tns_type != TNS_TYPE_DATA) return 0;
        size_t ttc = TNS_HDR_LEN;
        if (ttc >= n) return 0;
        if (data[ttc] != 0x04) return 0; // 0x04 = Execute
        if (ttc + 3 >= n) return 0;
        return get_be16(data + ttc + 1);
}

/**
 * Extract statement id from a "close cursor" TTC packet.
 * @param data  Packet buffer.
 * @param n     Buffer length.
 * @return      Statement id, or 0 if not found.
 */
static uint32_t extract_stmtid_from_ttc_close(const uint8_t *data, size_t n)
{
        if (n < TNS_HDR_LEN + 3) return 0;
        uint8_t tns_type = data[4];
        if (tns_type != TNS_TYPE_DATA) return 0;
        size_t ttc = TNS_HDR_LEN;
        if (ttc >= n) return 0;
        if (data[ttc] != 0x08) return 0; // 0x08 = Close Cursor
        if (ttc + 3 >= n) return 0;
        return get_be16(data + ttc + 1);
}

/**
 * Log a query or statement event.
 * @param prefix   Descriptive text.
 * @param query    SQL (may be NULL).
 * @param stmt_id  Statement handle.
 */
static void log_query(const char *prefix, const char *query, uint32_t stmt_id)
{
        if (query)
                printf("%s: %s [stmt_id=0x%04x]\n", prefix, query, stmt_id);
        else
                printf("%s: [stmt_id=0x%04x]\n", prefix, stmt_id);
}

/**
 * Process a client request.
 * Extracts, stores, associates, or removes statements depending on TNS message type.
 */
static void _client_req(db_s *db, const char *buff, const size_t n)
{
        const uint8_t *data = (const uint8_t *)buff;

        // 1. "parse" packet (add query and handle)
        uint32_t stmt_id = 0;
        char    *sql     = extract_sql_from_ttc_parse(data, n, &stmt_id);
        if (stmt_id && sql) {
                db_add_statement(db, stmt_id, sql);
                log_query("PREPARED QUERY", sql, stmt_id);
                free(sql);
                return;
        }
        // 2. "execute" packet (lookup query by id)
        stmt_id = extract_stmtid_from_ttc_execute(data, n);
        if (stmt_id) {
                const char *q = db_find_query(db, stmt_id);
                if (q)
                        log_query("EXECUTING PREPARED QUERY", q, stmt_id);
                else
                        log_query("EXECUTING UNKNOWN QUERY", NULL, stmt_id);
                return;
        }
        // 3. "close cursor" packet (remove handle)
        stmt_id = extract_stmtid_from_ttc_close(data, n);
        if (stmt_id) {
                db_remove_statement(db, stmt_id);
                log_query("CLOSING CURSOR/RECYCLE ID", NULL, stmt_id);
                return;
        }
}

/**
 * Process a server response (not implemented).
 */
static void _server_req(db_s *db, const char *buff, const size_t n)
{
        (void)db;
        (void)buff;
        (void)n;
        // Optionally: extract errors, handle assignments, etc.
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
