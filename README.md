# AsyncTalk Engine: C++ Asynchronous TCP Chat Server

**AsyncTalk** is a high-performance, multithreaded asynchronous TCP chat server and non-blocking terminal client written in C++17 using the **Asio** C++ library, featuring custom binary length-prefixed protocol framing, thread-safe session state machine management, and SQLite-backed message history persistence.

---

## 1. Architecture & Protocol Sequence

AsyncTalk separates TCP byte-stream transport handling from higher-level chat protocol message parsing and connection state management:

![Transport vs Protocol Separation](./Docs/image-3.png)

### System Architecture Diagram

```mermaid
graph TD
    Client1[Client 1] -->|TCP Socket| IoContext[Asio io_context Event Loop]
    Client2[Client 2] -->|TCP Socket| IoContext
    ClientN[Client N] -->|TCP Socket| IoContext

    subgraph ThreadPool[ThreadPool - 4 Worker Threads]
        T1[Worker Thread 1]
        T2[Worker Thread 2]
        T3[Worker Thread 3]
        T4[Worker Thread 4]
    end

    IoContext --> ThreadPool
    ThreadPool --> Registry[ClientRegistry - std::mutex Map]
    Registry --> StateMachine[Connection State Machine: UNAUTHENTICATED -> AUTHENTICATED]
    Registry --> DB[DatabaseManager - SQLite3 Persistence]
```

<details>
<summary><b>Click to expand draw.io / Mermaid XML diagram code for System Architecture</b></summary>

```xml
<mxfile host="app.diagrams.net">
  <diagram name="AsyncTalk Architecture">
    <mxGraphModel dx="1000" dy="600" grid="1" gridSize="10" guides="1" tooltips="1" connect="1" arrows="1" fold="1" page="1" pageScale="1" pageWidth="827" pageHeight="1169">
      <root>
        <mxCell id="0" />
        <mxCell id="1" parent="0" />
        <mxCell id="client" value="TCP Clients" style="rounded=1;whiteSpace=wrap;html=1;fillColor=#dae8fc;strokeColor=#6c8ebf;" vertex="1" parent="1">
          <mxGeometry x="60" y="140" width="120" height="60" as="geometry" />
        </mxCell>
        <mxCell id="asio" value="Asio io_context &amp; Event Loop" style="rounded=1;whiteSpace=wrap;html=1;fillColor=#d5e8d4;strokeColor=#82b366;" vertex="1" parent="1">
          <mxGeometry x="240" y="140" width="180" height="60" as="geometry" />
        </mxCell>
        <mxCell id="pool" value="4 Worker Threads (io.run)" style="rounded=1;whiteSpace=wrap;html=1;fillColor=#ffe6cc;strokeColor=#d79b00;" vertex="1" parent="1">
          <mxGeometry x="470" y="140" width="180" height="60" as="geometry" />
        </mxCell>
        <mxCell id="registry" value="ClientRegistry &amp; Session State" style="rounded=1;whiteSpace=wrap;html=1;fillColor=#e1d5e7;strokeColor=#9673a6;" vertex="1" parent="1">
          <mxGeometry x="470" y="250" width="180" height="60" as="geometry" />
        </mxCell>
        <mxCell id="db" value="DatabaseManager (SQLite3)" style="rounded=1;whiteSpace=wrap;html=1;fillColor=#f8cecc;strokeColor=#b85450;" vertex="1" parent="1">
          <mxGeometry x="470" y="360" width="180" height="60" as="geometry" />
        </mxCell>
        <mxCell id="e1" edge="1" parent="1" source="client" target="asio">
          <mxGeometry relative="1" as="geometry" />
        </mxCell>
        <mxCell id="e2" edge="1" parent="1" source="asio" target="pool">
          <mxGeometry relative="1" as="geometry" />
        </mxCell>
        <mxCell id="e3" edge="1" parent="1" source="pool" target="registry">
          <mxGeometry relative="1" as="geometry" />
        </mxCell>
        <mxCell id="e4" edge="1" parent="1" source="registry" target="db">
          <mxGeometry relative="1" as="geometry" />
        </mxCell>
      </root>
    </mxGraphModel>
  </diagram>
</mxfile>
```
</details>

### Multi-Client Interaction Sequence Diagram
The sequence diagram below illustrates the exact message flow between multiple clients (`Client A`, `Client B`, `Client C`) and the `Server`:

![Multi-Client Protocol Sequence Diagram](./Docs/image-1.png)

### Complete System Protocol Sequence
The detailed system-level sequence diagram covers network socket operations, framing parsing, database persistence, and asynchronous worker execution:

![Complete Protocol Sequence Diagram](./Docs/Final_sequence_diagram.png)

---

## 2. Protocol Specification & Framing

AsyncTalk implements a strict binary application-level wire protocol specified in [PROTOCOL.md](PROTOCOL.md).

### Wire Frame Format
Every frame transmitted over TCP consists of a **4-byte Big-Endian Length header**, followed by a **1-byte Message Type**, and `N` bytes of payload:

![Message Framing](./Docs/message_framing.png)

| Field | Size | Byte Order | Description |
| :--- | :--- | :--- | :--- |
| **Length** | 4 bytes | Big-Endian (`uint32_t`) | Number of bytes in `Type + Payload` |
| **Type** | 1 byte | `uint8_t` | Identifies `MessageType` enum |
| **Payload** | N bytes | Raw Bytes | Type-specific binary message data |

<details>
<summary><b>Click to expand draw.io XML code for Wire Frame Format</b></summary>

```xml
<mxfile host="app.diagrams.net">
  <diagram name="Message Framing">
    <mxGraphModel dx="800" dy="400" grid="1" gridSize="10" guides="1" tooltips="1" connect="1" arrows="1" fold="1" page="1" pageScale="1" pageWidth="827" pageHeight="1169">
      <root>
        <mxCell id="0" />
        <mxCell id="1" parent="0" />
        <mxCell id="len" value="Length (4 Bytes)&#xa;uint32_t (big-endian)" style="rounded=0;whiteSpace=wrap;html=1;fillColor=#dae8fc;strokeColor=#6c8ebf;fontStyle=1;" vertex="1" parent="1">
          <mxGeometry x="100" y="160" width="180" height="60" as="geometry" />
        </mxCell>
        <mxCell id="type" value="Type (1 Byte)&#xa;MessageType enum" style="rounded=0;whiteSpace=wrap;html=1;fillColor=#d5e8d4;strokeColor=#82b366;fontStyle=1;" vertex="1" parent="1">
          <mxGeometry x="280" y="160" width="140" height="60" as="geometry" />
        </mxCell>
        <mxCell id="payload" value="Payload (N Bytes)&#xa;Type-specific payload data" style="rounded=0;whiteSpace=wrap;html=1;fillColor=#ffe6cc;strokeColor=#d79b00;fontStyle=1;" vertex="1" parent="1">
          <mxGeometry x="420" y="160" width="260" height="60" as="geometry" />
        </mxCell>
      </root>
    </mxGraphModel>
  </diagram>
</mxfile>
```
</details>

### LOGIN Payload Encoding
For authentication requests (`LOGIN`), strings are serialized using `uint16_t` network byte-order length prefixes:

![LOGIN Payload Format](./Docs/image.png)

### Connection State Machine
The server enforces connection states per client session (`UNAUTHENTICATED` -> `AUTHENTICATED` -> `TERMINATED`), rejecting unauthorized action types from unauthenticated connections:

![Connection State Machine](./Docs/image-2.png)

### Supported Message Types
- `LOGIN` (`0x01`): Client -> Server. Carries length-prefixed `username` and `password`.
- `LOGIN_ACK` (`0x02`): Server -> Client. Carries status byte (`0x00` = Success, `0x01` = Invalid Credentials, `0x02` = Already Logged In, `0x03` = Error).
- `MSG` (`0x03`): Client <-> Server. First payload byte is `MsgSubtype` (`0x01` CHAT, `0x02` USER_JOINED, `0x03` USER_LEFT).
- `JOIN` (`0x04`): Client -> Server. Room join request.
- `LEAVE` (`0x05`): Client -> Server. Room leave request.
- `TERMINATE` (`0x06`): Client <-> Server. Graceful connection close.

---

## 3. Why Async I/O Over Thread-Per-Connection?

In a traditional **thread-per-connection** architecture:
- Each client connection allocates a dedicated OS thread.
- **Memory Overhead**: Each thread reserves 2MB to 8MB of default stack space. 10,000 concurrent clients consume 20GB-80GB of RAM purely for thread stacks before handling any logic.
- **CPU Overhead**: Thousands of active threads cause excessive OS kernel context-switching, thrashing CPU caches and drastically lowering throughput.

In **AsyncTalk's Asynchronous I/O** architecture:
- Non-blocking socket I/O multiplexing (`epoll` on Linux, `kqueue` on macOS, IOCP on Windows) handles thousands of concurrent socket descriptors using a single event loop core.
- **Thread Pool Scaling**: A small worker thread pool (e.g., 4 threads) calls `io_context.run()`, maximizing multi-core CPU hardware usage without stack memory inflation or CPU context-switch churn.
- **Memory Efficiency**: Connections are cheap state objects (`Session`), scaling easily to thousands of concurrent users.

---

## 4. Build & Run Instructions

### Prerequisites
- C++17 compatible compiler (`g++` >= 9 or `clang` >= 10)
- CMake >= 3.16
- Standalone Asio headers (included via CMake path or system package `libasio-dev`)

### Building the Project
```bash
# Clone and enter directory
cd async-talk

# Configure CMake build directory
cmake -B build

# Build all targets
cmake --build build
```

### Running the Server
```bash
./build/async-talk server
```
The server will start listening on port `8080` with 4 worker threads and SQLite history persistence enabled.

### Running Clients
Open separate terminal windows and launch clients:
```bash
./build/async-talk client
```
Enter username (e.g. `alice`) and password (`password123`).

### Running Unit Test Suites
```bash
# Message encoding/decoding & string packing tests
./build/Message_test

# ClientRegistry & Session state machine tests
./build/Registry_test
```

---

## 5. Known Limitations & Future Work

- **TLS Encryption (`asio::ssl`)**: Communication currently uses plain TCP. Adding TLS requires wrapping sockets in `asio::ssl::stream<asio::ip::tcp::socket>` with self-signed certificate generation (`openssl req -x509 -newkey rsa:2048 -keyout server.key -out server.crt -days 365 -nodes`).
- **Real Password Hashing**: Passwords are currently validated using an in-memory map. Production implementation should integrate bcrypt or Argon2 password hashing.
- **Multi-Room Channel Filtering**: Room JOIN/LEAVE messages are parsed; full multi-channel routing can be extended by adding room IDs to `Session`.
- **Private Direct Messaging (DMs)**: Routing messages by target username.
