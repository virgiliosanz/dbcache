# PostgreSQL Protocol Overview

## Introduction

The PostgreSQL protocol is a flexible, message-based, mostly binary protocol used for communication between PostgreSQL clients (psql, libpq, JDBC, etc.) and the PostgreSQL server. It typically operates over TCP (default port 5432) or Unix domain sockets.

## Protocol Phases

### 1. Startup & Authentication

- **Startup Message:** Client sends a startup packet (protocol version, user, database, etc.).
- **Authentication:** Server responds with authentication request (cleartext, MD5, SCRAM, etc.).
- **Parameter Status/Ready:** Once authenticated, the server sends configuration/parameter status, then a `ReadyForQuery` message.

### 2. Command Phase (Query Execution)

After authentication, the client communicates with the server using a series of **messages** (each with a 1-byte type, 4-byte length, and payload).

#### Common client message types:

- **Simple Query (`Q`):** Sends a full SQL query in one step.  
  - Format: `Q` [length][SQL string (null-terminated)]
- **Parse (`P`):** Prepares a SQL statement.  
  - Format: `P` [length][statement name][query][parameter type OIDs]
- **Bind (`B`):** Binds parameter values to a prepared statement, creating a portal.
- **Execute (`E`):** Executes a portal (bound parameters).
- **Describe (`D`):** Asks for description of a prepared statement or portal.
- **Close (`C`):** Closes a statement or portal.
- **Sync (`S`):** Signals the end of a set of messages (required for some operations).

#### Common server replies:

- **CommandComplete (`C`):** Command finished (with tag).
- **ReadyForQuery (`Z`):** Server is ready for a new query.
- **RowDescription (`T`):** Describes columns of a result.
- **DataRow (`D`):** Row of data.
- **ParseComplete (`1`), BindComplete (`2`), CloseComplete (`3`):** Acknowledge various client messages.
- **ErrorResponse (`E`):** Indicates an error.
- **ParameterStatus (`S`):** Parameter or setting.

## Simple vs. Extended Query Protocol

- **Simple Query (`Q`):**  
  - All-in-one: client sends a full SQL statement, server executes immediately.
  - Each `Q` message contains the entire SQL string.
- **Extended Query (Prepared Statements):**  
  - More efficient for repeated execution.
  - Steps:
    1. **Parse (`P`):** Client sends statement name and SQL. Server responds with `ParseComplete`.
    2. **Bind (`B`):** Client binds parameters to statement (creating a portal). Server responds with `BindComplete`.
    3. **Execute (`E`):** Client executes the portal. Server sends results.
    4. **Close (`C`):** Client can close statement or portal to free resources.

- The client can use unnamed statements/portals (empty names) or assign names.

## Tracking Queries

- **Simple queries:** SQL is sent in cleartext with each `Q` message.
- **Prepared statements:**
    - The SQL query is sent in the `P` (Parse) message, associated with a statement name (often client-generated).
    - The client executes the statement via `B` (Bind), `E` (Execute) referencing the statement or portal name.
    - The mapping is: statement name → SQL query.
    - When the statement is closed (with `C` message), the mapping should be removed.
- **Portal:**  
    - A portal is a bound instance of a prepared statement (statement name + parameters).
    - For most real-world use, the portal name is often an empty string; you typically only need to map statement names to SQL.

## Packet/message structure

- All messages: `[1 byte type][4 bytes length][payload]`
- `Q` (Simple Query):  
  - 1 byte 'Q', length (int32), SQL string (null-terminated)
- `P` (Parse):  
  - 1 byte 'P', length (int32), statement name (null-terminated), SQL (null-terminated)
- `B` (Bind):  
  - 1 byte 'B', length (int32), portal name (null-terminated), statement name (null-terminated), etc.
- `E` (Execute):  
  - 1 byte 'E', length (int32), portal name (null-terminated), etc.
- `C` (Close):  
  - 1 byte 'C', length (int32), type ('S'=statement/'P'=portal), name (null-terminated)

## Summary

- The PostgreSQL protocol is message-based and supports both simple and extended (prepared) queries.
- To track all SQL, map statement names to SQL on `P` (Parse), look up on `B`/`E` (Bind/Execute), and remove on `C` (Close).
- For simple queries, log the SQL in the `Q` message.

## References

- [PostgreSQL Protocol Documentation](https://www.postgresql.org/docs/current/protocol.html)
- [Extended Query Protocol](https://www.postgresql.org/docs/current/protocol-flow.html#PROTOCOL-FLOW-EXT-QUERY)
