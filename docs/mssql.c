/**
 * db_tds_proxy.c
 *
 * Simple proxy/parser for Microsoft SQL Server TDS protocol (as used by FreeTDS).
 *
 * This code allows extraction and association of SQL queries and statement handles
 * from TDS packets, enabling SQL auditing, logging, or traffic manipulation.
 *
 * Protocol summary:
 * - SQL Batch: direct SQL (packet type 0x01).
 * - Prepare: (sp_prepare/sp_prepexec) via RPC, returns a handle; maps handle <-> query.
 * - Execute: (sp_execute) via RPC, only handle is sent; look up associated query.
 * - Deallocate: (sp_unprepare), closes the handle and removes it from the map.
 * - Data is in UTF-16LE and offsets must be parsed carefully.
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
 * Remove a statement entry (on handle close/deallocate).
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

// Extraction utilities (little-endian)
static uint16_t get_le16(const uint8_t *b)
{
        return (b[1] << 8) | b[0];
}
static uint32_t get_le32(const uint8_t *b)
{
        return (b[3] << 24) | (b[2] << 16) | (b[1] << 8) | b[0];
}

#define TDS_PKT_TYPE_QUERY 1
#define TDS_PKT_TYPE_RPC 3

/**
 * Extract a direct SQL query from a SQL Batch packet (type 0x01).
 * @param data    Packet buffer.
 * @param n       Buffer length.
 * @return        Extracted SQL query (malloc'd) or NULL if not direct query.
 */
static char *extract_sql_query(const uint8_t *data, size_t n)
{
        if (n < 8) return NULL;
        uint8_t type = data[0];
        if (type != TDS_PKT_TYPE_QUERY) return NULL;
        size_t sql_offset = 8;
        if (sql_offset >= n) return NULL;
        size_t sql_len = n - sql_offset;
        if (sql_len < 2) return NULL;
        size_t s = sql_offset;
        while (s + 1 < n) {
                if (data[s] == 0 && data[s + 1] == 0) break;
                s += 2;
        }
        sql_len = s - sql_offset;
        if (sql_len == 0 || sql_len > n - sql_offset) return NULL;
        char  *sql = malloc(sql_len / 2 + 1);
        size_t j   = 0;
        for (size_t i = 0; i < sql_len; i += 2) {
                sql[j++] = data[sql_offset + i];
        }
        sql[j] = '\0';
        return sql;
}

/**
 * Extract handle and SQL from a prepare packet (sp_prepexec/sp_prepare) TDS71+ RPC.
 * @param data        Packet buffer.
 * @param n           Buffer length.
 * @param out_handle  Output: statement handle.
 * @param out_sql     Output: SQL query (malloc'd).
 * @return            1 if found, 0 if not.
 */
static int extract_prepare(const uint8_t *data, size_t n, uint32_t *out_handle,
                           char **out_sql)
{
        if (n < 8) return 0;
        uint8_t type = data[0];
        if (type != TDS_PKT_TYPE_RPC) return 0;
        size_t     offset           = 8;
        const char prepexec_utf16[] = { 's', 0, 'p', 0, '_', 0, 'p', 0,
                                        'r', 0, 'e', 0, 'p', 0, 'e', 0,
                                        'x', 0, 'e', 0, 'c', 0, 0,   0 };
        const char prepare_utf16[]  = { 's', 0, 'p', 0, '_', 0, 'p', 0,
                                        'r', 0, 'e', 0, 'p', 0, 'a', 0,
                                        'r', 0, 'e', 0, 0,   0 };
        for (; offset + sizeof(prepexec_utf16) < n; ++offset) {
                if (memcmp(data + offset, prepexec_utf16,
                           sizeof(prepexec_utf16)) == 0 ||
                    memcmp(data + offset, prepare_utf16,
                           sizeof(prepare_utf16)) == 0)
                {
                        break;
                }
        }
        if (offset + sizeof(prepexec_utf16) >= n) return 0;
        offset += sizeof(prepexec_utf16);
        for (; offset + 4 < n; ++offset) {
                uint32_t h = get_le32(data + offset);
                if (h > 0) {
                        if (out_handle) *out_handle = h;
                        break;
                }
        }
        for (; offset + 4 < n; ++offset) {
                if (data[offset] != 0 || data[offset + 1] != 0) {
                        uint16_t len = get_le16(data + offset);
                        if (len > 0 && offset + 2 + len * 2 <= n) {
                                char *sql = malloc(len + 1);
                                for (uint16_t i = 0; i < len; ++i)
                                        sql[i] = data[offset + 2 + i * 2];
                                sql[len] = '\0';
                                if (out_sql) *out_sql = sql;
                                return 1;
                        }
                }
        }
        return 0;
}

/**
 * Extract handle from an EXECUTE (sp_execute) TDS71+ RPC packet.
 * @param data  Packet buffer.
 * @param n     Buffer length.
 * @return      Handle, or 0 if not found.
 */
static uint32_t extract_execute_handle(const uint8_t *data, size_t n)
{
        if (n < 8) return 0;
        uint8_t type = data[0];
        if (type != TDS_PKT_TYPE_RPC) return 0;
        size_t     offset          = 8;
        const char execute_utf16[] = { 's', 0, 'p', 0, '_', 0, 'e', 0,
                                       'x', 0, 'e', 0, 'c', 0, 'u', 0,
                                       't', 0, 'e', 0, 0,   0 };
        for (; offset + sizeof(execute_utf16) < n; ++offset) {
                if (memcmp(data + offset, execute_utf16,
                           sizeof(execute_utf16)) == 0)
                {
                        break;
                }
        }
        if (offset + sizeof(execute_utf16) >= n) return 0;
        offset += sizeof(execute_utf16);
        for (; offset + 4 < n; ++offset) {
                uint32_t h = get_le32(data + offset);
                if (h > 0) return h;
        }
        return 0;
}

/**
 * Extract handle from a DEALLOCATE (sp_unprepare) TDS71+ RPC packet.
 * @param data  Packet buffer.
 * @param n     Buffer length.
 * @return      Handle, or 0 if not found.
 */
static uint32_t extract_deallocate_handle(const uint8_t *data, size_t n)
{
        if (n < 8) return 0;
        uint8_t type = data[0];
        if (type != TDS_PKT_TYPE_RPC) return 0;
        size_t     offset            = 8;
        const char unprepare_utf16[] = { 's', 0, 'p', 0, '_', 0, 'u', 0, 'n', 0,
                                         'p', 0, 'r', 0, 'e', 0, 'p', 0, 'a', 0,
                                         'r', 0, 'e', 0, 0,   0 };
        for (; offset + sizeof(unprepare_utf16) < n; ++offset) {
                if (memcmp(data + offset, unprepare_utf16,
                           sizeof(unprepare_utf16)) == 0)
                {
                        break;
                }
        }
        if (offset + sizeof(unprepare_utf16) >= n) return 0;
        offset += sizeof(unprepare_utf16);
        for (; offset + 4 < n; ++offset) {
                uint32_t h = get_le32(data + offset);
                if (h > 0) return h;
        }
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
 * Extracts, stores, associates, or removes statements depending on TDS message type.
 */
static void _client_req(db_s *db, const char *buff, const size_t n)
{
        const uint8_t *data = (const uint8_t *)buff;

        // 1. SQL Batch direct query
        char *sql = extract_sql_query(data, n);
        if (sql) {
                log_query("DIRECT QUERY", sql, 0);
                free(sql);
                return;
        }
        // 2. PREPARE (sp_prepexec/sp_prepare)
        uint32_t handle = 0;
        char    *q      = NULL;
        if (extract_prepare(data, n, &handle, &q)) {
                db_add_statement(db, handle, q);
                log_query("PREPARED QUERY", q, handle);
                free(q);
                return;
        }
        // 3. EXECUTE (sp_execute)
        handle = extract_execute_handle(data, n);
        if (handle) {
                const char *q = db_find_query(db, handle);
                if (q)
                        log_query("EXECUTING PREPARED QUERY", q, handle);
                else
                        log_query("EXECUTING UNKNOWN QUERY", NULL, handle);
                return;
        }
        // 4. DEALLOCATE (sp_unprepare)
        handle = extract_deallocate_handle(data, n);
        if (handle) {
                db_remove_statement(db, handle);
                log_query("DEALLOCATE/RECYCLE HANDLE", NULL, handle);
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
