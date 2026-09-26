
---

## 10. Real Engineering Challenges & Solutions

When asked in an interview: *"What were the toughest technical challenges you faced while building AsyncTalk, and how did you solve them?"*, use these 5 concrete, codebase-grounded examples:

### Challenge 1: Handling TCP Stream Framing & Packet Fragmentation
* **The Problem**: TCP is a stream-oriented transport with no concept of message boundaries. incoming network frames can arrive fragmented across multiple `recv()` calls or combined together in a single socket buffer. The initial code assumed a single read contained a complete message, causing garbled payload parsing under network jitter.
* **The Solution**: Implemented a strict 2-stage async read pipeline in `Server.cpp` and `Client.cpp`. Stage 1 reads exactly 4 bytes into a header buffer via `asio::async_read`, decodes the payload length using `ntohl()`, and validates that $0 < \text{length} \le 1\text{MB}$. Stage 2 issues a second `asio::async_read` for the exact payload length before handing the complete buffer to `Message::decode()`.

### Challenge 2: Transitioning from Raw Payloads to Typed Protocol Enums
* **The Problem**: Early iterations of the codebase used raw payload strings, forcing server code to manually peel off `(*data)[0]` bytes in `Server.cpp` to check message types, creating fragile, untyped byte manipulation code.
* **The Solution**: Refactored `Message.hpp` to introduce strongly-typed C++17 `enum class MessageType : uint8_t` (`LOGIN`, `LOGIN_ACK`, `MSG`, `JOIN`, `LEAVE`, `TERMINATE`) and `enum class MsgSubtype : uint8_t` (`CHAT`, `USER_JOINED`, `USER_LEFT`). Added string packing helpers (`appendString` / `readString`) with `uint16_t` length prefixes (`htons`/`ntohs`) to guarantee safe, structured binary serialization.

### Challenge 3: Multithreaded Race Conditions Across Worker Threads
* **The Problem**: Running `io_context.run()` across a 4-thread worker pool caused concurrent threads to mutate client socket lists simultaneously during broadcast, leading to data races and premature object destruction while async I/O handlers were still pending.
* **The Solution**: Created `ClientRegistry` protected by `std::mutex` to synchronize session additions, removals, and broadcast loops. Made `Session` inherit from `std::enable_shared_from_this<Session>`, passing `shared_from_this()` into Asio async lambda callbacks so session objects remain memory-safe until all active handlers finish.

### Challenge 4: Non-Blocking Terminal Client (Input vs Network Reception)
* **The Problem**: `std::getline(std::cin, line)` is a blocking system call. If executed on the same thread as network I/O, the client would freeze incoming chat broadcast rendering whenever the user was mid-typing.
* **The Solution**: Decoupled network I/O from user input in `Client.cpp`. The Asio event loop runs on a dedicated background thread (`thread ioThread([&io]() { io.run(); });`) processing incoming `async_read` frames, while the main thread handles `std::cin` input and posts outgoing writes asynchronously using `asio::post`.

### Challenge 5: Synchronizing SQLite Writes & Correcting History Replay Order
* **The Problem**: Multiple worker threads writing broadcast chat messages to SQLite simultaneously could cause database handle corruption or `SQLITE_BUSY` errors. Additionally, fetching `SELECT ... ORDER BY id DESC LIMIT 20` for login replay returned messages in reverse chronological order (newest first).
* **The Solution**: Wrapped all SQLite statement executions (`sqlite3_prepare_v2`, `sqlite3_step`) inside `DatabaseManager` using `std::lock_guard<std::mutex> lock(mutex_)`. Added `std::reverse(records.begin(), records.end())` to order history correctly (oldest to newest) before replaying to newly logged-in clients.
