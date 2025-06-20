# MySQL Protocol Overview

## Introduction

The MySQL protocol is a custom, packet-based, binary protocol used for communication between MySQL clients and the MySQL server. It is used by the official MySQL CLI, libraries (libmysql, MySQL Connector), and many third-party tools.

The protocol operates over TCP (default port 3306), but can also use Unix domain sockets on local systems.

## Protocol Phases

### 1. Handshake

- **Server Greeting:** When a client connects, the server sends a handshake packet containing protocol version, server version, connection ID, and salt for authentication.
- **Client Response:** The client responds with authentication data (username, password hash, capabilities, database to use, etc.).
- **Authentication Result:** The server replies with OK packet (success), ERR packet (failure), or further authentication steps (e.g., for plugins).

### 2. Command Phase

Once authenticated, the client sends commands encoded as packets.
Each packet has a 4-byte header (3 bytes payload length, 1 byte sequence number) followed by the payload.

#### Common client commands:

- **COM_QUERY (0x03):** Executes an SQL statement (e.g., `SELECT * FROM users`). The query is sent as a UTF-8 string after the command byte.
- **COM_STMT_PREPARE (0x16):** Prepare a query for server-side prepared statement. Returns a statement ID and parameter/column info.
- **COM_STMT_EXECUTE (0x17):** Execute a prepared statement using a statement ID and bound parameters.
- **COM_STMT_CLOSE (0x19):** Closes a prepared statement, freeing the statement ID.
- **COM_INIT_DB (0x02):** Change the default database.
- **Other commands:** COM_PING, COM_QUIT, etc.

#### Server replies:

- **OK Packet:** Command succeeded (affected rows, last insert id, status flags).
- **ERR Packet:** Command failed (error code, message).
- **Result Set:** For queries returning rows (e.g., SELECT), the server sends a column definition packet per column, then row data, then an EOF/OK packet.
- **For prepared statements:** After COM_STMT_PREPARE, server sends a STMT_PREPARE_OK packet (with statement ID, param/col count).

## Prepared Statements

- **Preparation:** Client sends `COM_STMT_PREPARE` + query. Server returns statement ID.
- **Execution:** Client sends `COM_STMT_EXECUTE` + statement ID + parameters.
- **Reusing:** The same statement ID can be used multiple times with different parameters.
- **Closing:** Client sends `COM_STMT_CLOSE` + statement ID to free resources.

## Tracking Queries

To track which SQL is executed:

- For direct queries (`COM_QUERY`), the SQL is sent as plaintext in the packet.
- For prepared statements, the SQL is only sent in `COM_STMT_PREPARE`; subsequent `COM_STMT_EXECUTE` commands only reference the statement ID.
- To log/audit all queries, you must map statement IDs to SQL when prepared, and look them up on execute. Remove the mapping on close.

## Packet Structure (simplified)

```
[3 bytes payload length][1 byte seq][payload...]
```
Payload for COM_QUERY:
```
[0x03][SQL string (UTF-8)]
```
Payload for COM_STMT_PREPARE:
```
0x16 [SQL string]
```
Payload for COM_STMT_EXECUTE:
```
0x17 [4 bytes statement id][flags][iteration][param bitmap][parameters...]
```
Payload for COM_STMT_CLOSE:
```
0x19 [4 bytes statement id]
```

## Result Sets

For SELECTs, the server sends:
- Column count (length-encoded integer)
- Column definitions
- Row data (each row is a series of length-encoded strings)

## Summary

- MySQL protocol is binary and packet-based.
- Queries are sent either directly (`COM_QUERY`) or as prepared statements (`COM_STMT_PREPARE`/`COM_STMT_EXECUTE`).
- To track all query text including prepared statements, you must map statement IDs to queries on prepare, and use the mapping on execute, cleaning up on close.

## References

- [MySQL Internals Protocol Description](https://dev.mysql.com/doc/internals/en/client-server-protocol.html)
- [COM_QUERY](https://dev.mysql.com/doc/internals/en/com-query.html)
- [Prepared Statements](https://dev.mysql.com/doc/internals/en/prepared-statements.html)
