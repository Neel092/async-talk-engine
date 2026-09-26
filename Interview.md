# AsyncTalk Engine: Technical Interview Guide & Deep-Dive

This document provides a comprehensive, empirically accurate technical reference for discussing the **AsyncTalk** project in engineering interviews. Every claim, schema, and architectural detail is grounded directly in the codebase implementation (`Message.hpp/cpp`, `Server.cpp`, `Client.cpp`, `Session.hpp`, `Registry.hpp`, `Database.hpp/cpp`, `PROTOCOL.md`, `CMakeLists.txt`, and `.github/workflows/build.yml`).

---

## 1. One-Paragraph Summary

AsyncTalk is a high-performance, multithreaded asynchronous TCP chat server and non-blocking terminal client built in C++17 using the **Asio** C++ networking library and an embedded **SQLite3** database. I evolved this project from an earlier synchronous thread-per-connection state into an event-driven system where a 4-thread worker pool (`io_context.run()`) handles thousands of concurrent connections over non-blocking sockets. The server enforces a custom 4-byte big-endian length-prefixed binary framing protocol with a state machine (`UNAUTHENTICATED` $\to$ `AUTHENTICATED` $\to$ `TERMINATED`), persisting chat messages to SQLite and replaying history to newly authenticated clients. The single most interesting technical challenge was implementing non-blocking, two-stage frame parsing over TCP stream fragmentation without race conditions or partial-read buffer corruptions across concurrent worker threads.

---

## 2. Architecture Overview

### System Architecture Diagram

```mermaid
graph TD
    subgraph Clients[TCP Clients]
        C1[Client 1]
        C2[Client 2]
        CN[Client N]
    end

    subgraph EventLoop[Asio Event Multiplexer]
        IoContext[asio::io_context]
    end

    subgraph ThreadPool[Worker Thread Pool - 4 Threads]
        T1[Worker Thread 1]
        T2[Worker Thread 2]
        T3[Worker Thread 3]
        T4[Worker Thread 4]
    end

    subgraph ServerLogic[Server Application Memory]
        Registry[ClientRegistry - std::mutex protected map]
        Session[Session State Machine]
    end

    subgraph Persistence[Disk Storage]
        DB[DatabaseManager - SQLite3]
    end

    C1 -->|TCP Socket| IoContext
    C2 -->|TCP Socket| IoContext
    CN -->|TCP Socket| IoContext

    IoContext --> T1 & T2 & T3 & T4
    ThreadPool --> Registry
    Registry --> Session
    Registry -->|Synchronous Mutex Lock| DB
```

### Execution Model & Threading
- **`asio::io_context`**: Central I/O event demultiplexer running across 4 worker threads launched in `Server.cpp` (`vector<thread> workers; workers.emplace_back([&io]() { io.run(); });`).
- **Client Registry**: `ClientRegistry` lives in global server memory (`g_registry`), containing `std::map<uint64_t, std::shared_ptr<Session>>` protected by a `std::mutex`.
- **Database Threading & Locking**: SQLite writes and history queries execute inside `DatabaseManager` (`g_db`), which uses `std::lock_guard<std::mutex>` to serialize all SQLite API calls across Asio worker threads.

### Full Connection Lifecycle
1. **TCP Connect**: Client connects to server IP (`127.0.0.1:8080`). Server accepts via continuous `startAccept()` and initializes a new `Session` with `ConnectionState::UNAUTHENTICATED`.
2. **TLS Handshake**: *Not implemented* (raw TCP stream; see Section 3).
3. **LOGIN Exchange**:
   - Client sends `LOGIN (0x01)` frame carrying `uint16_t` length-prefixed `username` and `password`.
   - Server validates credentials against in-memory user map (`g_userDb`), checks for duplicate logins via `g_registry.isUsernameLoggedIn()`, and updates state to `AUTHENTICATED`.
   - Server responds with `LOGIN_ACK (0x02)` carrying status `0x00` (Success).
4. **History Replay**: Server queries SQLite for the last 20 messages (`g_db.getLastMessages(20)`) and sends `[History]` messages to the newly authenticated client before broadcasting.
5. **JOIN & Chatting**:
   - Server broadcasts `MSG (0x03)` subtype `USER_JOINED (0x02)` to all existing clients.
   - Client sends chat text via `MSG (0x03)` subtype `CHAT (0x01)`.
   - Server inserts the chat text into SQLite (`g_db.saveMessage()`) and broadcasts to all other connected authenticated sessions.
6. **LEAVE / Graceful Disconnect**:
   - Client sends `TERMINATE (0x06)` or drops TCP socket (EOF / connection reset).
   - Server invokes `cleanupSession()`, marks state `TERMINATED`, removes session from `ClientRegistry`, and broadcasts `MSG (0x03)` subtype `USER_LEFT (0x03)`.

---

## 3. Why These Design Decisions (Interview Q&A)

### Q1: "Why async I/O (ASIO) instead of thread-per-connection?"
> **Answer**: In an earlier thread-per-connection model (like basic socket servers), each client connection mandates a dedicated OS thread. Each thread allocates 2MB–8MB of default stack memory, meaning 10,000 clients consume 20GB–80GB of RAM purely for idle thread stacks, while CPU kernel context-switching causes massive cache thrashing. In AsyncTalk, I used `asio::io_context` with non-blocking socket I/O multiplexing (`epoll` on Linux). A fixed pool of 4 worker threads processes I/O completion handlers for thousands of concurrent sockets, reducing memory overhead to small `Session` state objects while saturating CPU cores without stack inflation.

### Q2: "Why a custom length-prefixed binary protocol instead of JSON or text delimiters?"
> **Answer**: Delimited text protocols (e.g., newline-delimited `\n` or zero-byte `\0`) require scanning every byte in the incoming stream for delimiters, and string payloads containing the delimiter require escaping. JSON requires ASCII string parsing and object allocation overhead. Our binary protocol uses a fixed 4-byte big-endian integer header specifying payload length. The server reads exactly 4 bytes via `asio::async_read`, decodes the length via `ntohl()`, allocates a single contiguous buffer, and reads the exact frame payload in one step. This guarantees zero byte-scanning overhead and eliminates ambiguity.

### Q3: "Why SQLite specifically, and not Postgres/MySQL or an in-memory store?"
> **Answer**: SQLite was chosen because AsyncTalk runs as a single-process server binary where an embedded, zero-configuration database avoids external network daemon dependencies. An in-memory store like `std::vector` loses chat history on process restart, whereas SQLite provides file-backed crash resilience. SQLite stores data in a local file (`chat_history.db`) under the server working directory. It creates a single table `messages` with columns `id` (INTEGER PRIMARY KEY AUTOINCREMENT), `sender` (TEXT), `content` (TEXT), and `timestamp` (DATETIME DEFAULT CURRENT_TIMESTAMP).

### Q4: "How do you handle a client crashing mid-message vs a clean disconnect?"
> **Answer**: When a client sends a clean disconnect, it transmits a `TERMINATE (0x06)` frame, prompting the server to gracefully close the socket and remove the session. If a client crashes mid-message (process killed or network cable pulled), the server's pending `asio::async_read` on that socket receives an OS socket error (`asio::error::eof` or `asio::error::connection_reset`). `handleHeader` / `handleData` detects the error, aborts buffer parsing, and triggers `cleanupSession()`, removing the session from `g_registry` and broadcasting `USER_LEFT`.

### Q5: "What happens if the server crashes mid-conversation?"
> **Answer**: Because SQLite transactions execute synchronously during message broadcast, all chat messages written up to the crash moment are safely committed on disk in `chat_history.db`. Unsent frames in OS socket send buffers are lost. When the server restarts, `g_db.init("chat_history.db")` opens the existing database file. When clients reconnect and authenticate, the server executes `g_db.getLastMessages(20)`, fetching the last 20 persisted rows sorted by `id DESC`, reversing them into chronological order, and replaying them to the client before live broadcast resumes.

### Q6: "Why a mutex-protected shared map instead of a lock-free structure or one strand per session?"
> **Answer**: In `ClientRegistry`, sessions are stored in `std::map<uint64_t, std::shared_ptr<Session>>` protected by `std::mutex`. For a server handling typical client connection/disconnection rates, a `std::mutex` adds negligible microsecond-level latency while guaranteeing strict thread safety across worker threads. In a production system scaling to 100k+ concurrent writes, I would replace the single mutex by sharding the map across multiple bucket mutexes or wrapping per-session write queues with `asio::strand` to eliminate thread contention.

### Q7: "How does TLS fit in, and what's actually protected vs not?"
> **Answer**: **TLS is currently NOT implemented in this codebase** (the project runs over raw TCP on port 8080). As a result, connection traffic—including usernames and passwords in `LOGIN` frames—is transmitted in plaintext and vulnerable to network packet sniffing. To harden this for production, the TCP socket would be wrapped in `asio::ssl::stream<asio::ip::tcp::socket>` using OpenSSL (`libssl-dev`), performing an SSL/TLS handshake before `startReadHeader` begins the `LOGIN` state machine exchange.

### Q8: "How is the client able to receive messages while the user is typing?"
> **Answer**: In `Client.cpp`, after successful authentication, the client launches the Asio event loop on a dedicated background worker thread (`thread ioThread([&io]() { io.run(); });`). This background thread continuously executes `asio::async_read` loops to process incoming server broadcast frames and print them to stdout (`cout`). Meanwhile, the main thread remains blocked in a standard user input loop (`while (getline(cin, line))`). When the user inputs text, the main thread posts the write task to the background `io_context` using `asio::post`, ensuring input reading never blocks incoming network frame reception.

---

## 4. Data Storage Details

- **Database Engine**: Embedded SQLite3 (Amalgamation version 3.46.0 via `src/sqlite3.c` and `include/sqlite3.h`).
- **Database Schema**:
  ```sql
  CREATE TABLE IF NOT EXISTS messages (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      sender TEXT NOT NULL,
      content TEXT NOT NULL,
      timestamp DATETIME DEFAULT CURRENT_TIMESTAMP
  );
  ```
- **Physical Disk Location**: `chat_history.db` created in the execution working directory. It is explicitly listed in `.gitignore` and `.dockerignore`.
- **Write Triggers**: Triggered in `Server.cpp` `handleData()` every time an authenticated client sends a `MSG` frame with `MsgSubtype::CHAT (0x01)`.
- **Read Triggers**: Triggered in `Server.cpp` `handleLogin()` when a client successfully authenticates (`LOGIN_ACK status 0x00`). Executes `SELECT id, sender, content, timestamp FROM messages ORDER BY id DESC LIMIT 20;`.
- **Indexing**: Uses default primary key index on `id`. No secondary indexes exist currently because queries filter solely by primary key (`ORDER BY id DESC LIMIT 20`), which evaluates in $O(\log N + K)$ time.

---

## 5. Protocol Summary Table

### Wire Frame Structure

```text
+-------------------+-----------------+-------------------------------+
| Length (4 Bytes)  | Type (1 Byte)   | Payload (N Bytes)             |
| uint32_t (big-end)| MessageType enum| Type-specific payload data    |
+-------------------+-----------------+-------------------------------+
```

* **Byte Order**: Network byte order (**Big-Endian**) for length (`uint32_t`) and string length prefixes (`uint16_t`).

### Message Types Table

| Message Type | Value | Direction | Payload Structure & Encoding | Purpose |
| :--- | :---: | :---: | :--- | :--- |
| `LOGIN` | `0x01` | Client $\to$ Server | `[len: uint16_t][username: str][len: uint16_t][password: str]` | Authenticate client session |
| `LOGIN_ACK` | `0x02` | Server $\to$ Client | `[status: uint8_t]` (`0x00`=OK, `0x01`=Invalid, `0x02`=Dup, `0x03`=Err) | Respond to authentication |
| `MSG` | `0x03` | Client $\leftrightarrow$ Server | `[subtype: uint8_t][text/username: UTF-8 str]` | Chat text or user join/left event |
| `JOIN` | `0x04` | Client $\to$ Server | `[room_name: UTF-8 str]` | Request room join |
| `LEAVE` | `0x05` | Client $\to$ Server | `[room_name: UTF-8 str]` | Request room leave |
| `TERMINATE` | `0x06` | Client $\leftrightarrow$ Server | *Empty payload* (`Length = 1`) | Graceful connection termination |

### MSG Subtypes Table

| Subtype | Value | Meaning | Payload Content |
| :--- | :---: | :--- | :--- |
| `CHAT` | `0x01` | Normal chat text message | Formatted message string (`username: text`) |
| `USER_JOINED` | `0x02` | Notification that a user joined | Username string |
| `USER_LEFT` | `0x03` | Notification that a user left | Username string |

---

## 6. Concurrency & Failure Modes

### Thread Safety & Synchronization Mechanisms
1. **`ClientRegistry` (`g_registry`)**: Synchronized via `std::mutex mutex_`. Guarantees thread-safe insertion, removal, lookup, and atomic session iterations during broadcast across worker threads.
2. **`Session` (`std::shared_ptr<Session>`)**: Inherits from `std::enable_shared_from_this<Session>`. Passed into Asio async lambda callbacks to keep session objects alive while async I/O handlers are pending.
3. **`DatabaseManager` (`g_db`)**: Protected via `std::lock_guard<std::mutex> lock(mutex_)` on every SQLite API invocation (`sqlite3_step`, `sqlite3_prepare_v2`), preventing multithreaded SQLite handle corruption.

### Failure Mode Edge Cases & Behavior

| Edge Case Event | Handled Behavior & Recovery Mechanism |
| :--- | :--- |
| **Malformed Frame Header** | `handleHeader` checks if `length == 0` or `length > 1MB`. Rejects frame, logs error via `LOG_ERROR`, and calls `cleanupSession()`. |
| **Oversized Frame (> 1MB)** | Rejection enforced before allocating payload buffer. Prevents Denial-of-Service (DoS) memory exhaustion attacks. |
| **Partial TCP Read / Split Packets** | Handled by `asio::async_read`, which guarantees the completion handler is NOT invoked until all requested header (4 bytes) or payload (`length` bytes) arrive. |
| **Duplicate Username Login** | `handleLogin` checks `g_registry.isUsernameLoggedIn(username)`. Rejects login attempt with `LOGIN_ACK status 0x02`. |
| **Client Force Quit Mid-Message** | OS socket read returns `connection_reset` or `eof`. Captured in `handleHeader`/`handleData`, initiating `cleanupSession()` and broadcasting `USER_LEFT`. |
| **Server Restart with Existing DB** | Server re-opens `chat_history.db`, runs `CREATE TABLE IF NOT EXISTS`, and seamlessly serves history replay to reconnecting clients. |

---

## 7. What I'd Do Differently at Scale

1. **Horizontal Scaling & Multi-Server Pub/Sub**:
   - *Current Limit*: Single-process server capped by single-machine memory and network interface capacity.
   - *Production Fix*: Introduce a Redis Pub/Sub backplane. Server nodes subscribe to global message channels, broadcasting chat frames locally to connected socket sessions on that node.
2. **Password Hardening**:
   - *Current Limit*: Passwords stored/checked in plain text using in-memory `g_userDb`.
   - *Production Fix*: Store Argon2id or bcrypt salted hashes in an authentication database, checking hashes during `LOGIN`.
3. **Rate Limiting & Flood Protection**:
   - *Current Limit*: No token bucket or leaky bucket rate limiter per session.
   - *Production Fix*: Implement sliding window rate-limiting per `Session`, dropping clients that exceed 10 messages/sec.
4. **Asynchronous SQLite Write Queue**:
   - *Current Limit*: Synchronous SQLite writes inside `handleData` block worker thread during database disk flush.
   - *Production Fix*: Use a thread-safe ring buffer write queue consumed by a dedicated background database writer thread.
5. **Multi-Room Scope & Private DMs**:
   - *Current Limit*: `JOIN`/`LEAVE` messages parsed but broadcast is global.
   - *Production Fix*: Extend `Session` to hold `std::unordered_set<string> joined_rooms_` and route broadcasts exclusively to sessions matching the room ID or recipient target username.

---

## 8. Likely Interview Questions + Short Answers

1. **"Walk me through what happens from when a user types a message to when it appears on another client's screen."**
   > *Answer*: The client packs the text into a `MSG` frame (subtype `CHAT`), prepending a 4-byte length and 1-byte type header, sending it via `asio::async_write`. The server's Asio event loop receives bytes over TCP, reads 4 length bytes via `asio::async_read`, allocates payload space, reads the body, inserts the row into SQLite, and iterates through `g_registry` to invoke `async_write` to all other authenticated client sockets.

2. **"How did you prevent partial read bugs over TCP?"**
   > *Answer*: By using `asio::async_read` instead of `socket.async_read_some`. `async_read` buffers data internally and only triggers the completion callback once the full requested byte count (4-byte header or $N$-byte payload) is completely transferred.

3. **"How would you add a 'typing...' indicator feature?"**
   > *Answer*: Define a new `MsgSubtype::TYPING (0x04)`. When a client detects keypresses, it sends a lightweight `MSG` frame with subtype `0x04`. The server forwards it to room sessions without writing to SQLite.

4. **"How would you load-test this server?"**
   > *Answer*: Write a Python/Go benchmarking script using `asyncio` to spawn 5,000 TCP clients, perform `LOGIN`, send 10 msg/sec, and measure server memory utilization, throughput, and P99 message delivery latency.

5. **"What is your biggest design regret in this codebase?"**
   > *Answer*: Performing synchronous SQLite database writes directly inside worker thread completion handlers instead of queuing them to a background database writer thread.

6. **"How is this different from Slack or Discord under the hood?"**
   > *Answer*: Slack/Discord use WebSocket/HTTPS gateway servers with distributed Redis/Kafka pub-sub clusters, Cassandra/DynamoDB message stores, and CDN media servers, whereas AsyncTalk is a single-binary TCP C++ engine optimized for low-latency local socket performance.

7. **"Why did you use `std::enable_shared_from_this` in Session?"**
   > *Answer*: To pass `shared_from_this()` into Asio async lambda callbacks (`asio::async_write`), ensuring the `Session` object is never destructed while asynchronous I/O handlers remain pending.

8. **"Why did you use big-endian network byte order for length fields?"**
   > *Answer*: Big-endian is standard network byte order. `htonl()` and `ntohl()` convert integers between host CPU byte order (little-endian on x86) and network byte order, ensuring cross-platform protocol compatibility.

9. **"What happens if a client sends a 2GB message frame length?"**
   > *Answer*: `handleHeader` checks if `length > MAX_FRAME_SIZE` (1MB). If exceeded, it rejects the frame immediately without allocating memory, logs an error, and terminates the session to prevent memory exhaustion DoS attacks.

10. **"How did you test your server components?"**
    > *Answer*: Using assert-based unit test executables (`Message_test` for protocol encoding/decoding and string packing; `Registry_test` for `ClientRegistry` state management) integrated into GitHub Actions CI workflows.

---

## 9. Quick Facts Cheat Sheet

* **Language / Standard**: C++17 (`set(CMAKE_CXX_STANDARD 17)` in `CMakeLists.txt`)
* **Core Networking Library**: Standalone Asio (`#include <asio.hpp>`)
* **Build System**: CMake >= 3.16 (`CMakeLists.txt`)
* **Test Suite**: Assert-based unit test binaries (`Message_test`, `Registry_test`)
* **Database Engine**: Embedded SQLite3 (Amalgamation `src/sqlite3.c`, `include/sqlite3.h`)
* **TLS / Encryption**: **Not Implemented** (Plaintext TCP over port 8080; documented as future work)
* **CI/CD Pipeline**: GitHub Actions (`.github/workflows/build.yml`) on Ubuntu 22.04 runner
* **Source Lines of Code (LOC)**:
  - **Project Source Code** (excluding SQLite vendor amalgamation): **~1,555 lines**
  - **Complete Repository Total** (including SQLite amalgamation): **273,236 lines**
* **Development Timeline**: Built across 15 structured incremental implementation steps over **4 weeks (~1.5 hours/day)**.
