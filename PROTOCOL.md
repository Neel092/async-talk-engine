# Chat Application Protocol

## 1. Overview

This document defines the application-level protocol used for communication between the C++ chat client and chat server.

The protocol runs over a reliable byte-stream transport such as TCP.

Each application message is encoded using a length-prefixed binary frame.

---

## 2. Message Framing

Every message has the following structure:

![alt text](<./Docs/message_framing.png>)

### Fields

| Field   |    Size | Description                         |
| ------- | ------: | ----------------------------------- |
| Length  | 4 bytes | Number of bytes in `Type + Payload` |
| Type    |  1 byte | Identifies the message type         |
| Payload | N bytes | Message-specific data               |

---

## 3. Byte Order

All multi-byte integer fields use **network byte order (big-endian)**.

The 4-byte length field is an unsigned 32-bit integer:

```text
uint32_t
```

Maximum frame size:

```text
2^32 - 1 bytes
```

The implementation should impose a smaller practical maximum frame size to prevent excessive memory allocation.

---

## 4. Message Types

The protocol defines the following message types:

| Type      |  Value | Direction       | Purpose                         |
| --------- | -----: | --------------- | ------------------------------- |
| LOGIN     | `0x01` | Client → Server | Authenticate/login a user       |
| LOGIN_ACK | `0x02` | Server → Client | Response to LOGIN               |
| MSG       | `0x03` | Client ↔ Server | Send/receive a chat message     |
| JOIN      | `0x04` | Client → Server | Join a chat room                |
| LEAVE     | `0x05` | Client → Server | Leave a chat room               |
| TERMINATE | `0x06` | Client ↔ Server | Gracefully terminate connection |

Unknown message types must be rejected.

---

# 5. LOGIN

**Direction:**

```text
Client => Server
```

Used when a client wants to authenticate with the server.

### Payload

The payload contains:

```text
username
password
```

For the initial implementation, these fields are encoded as length-prefixed strings:

![alt text](./Docs/image.png)

Each string length is a `uint16_t` in network byte order.

---

# 6. LOGIN_ACK

**Direction:**

```text
Server => Client
```

Sent by the server in response to a `LOGIN`.

### Payload

The payload contains a status code.

Status values:

| Status | Meaning                    |
| ------ | -------------------------- |
| `0x00` | Login successful           |
| `0x01` | Invalid credentials        |
| `0x02` | Username already logged in |
| `0x03` | Server error               |

The server must send exactly one `LOGIN_ACK` for each `LOGIN` request.

---

# 7. MSG

**Direction:**

```text
Client => Server
Server => Client
```

Used to send chat messages.

### Payload

The payload contains:

`MSG` is used for:

1. Normal chat messages.
2. Server-generated room events.

The first byte of the `MSG` payload identifies the message subtype.

### MSG Subtypes

| Subtype     | Value  | Meaning                     |
| ----------- | ------ | --------------------------- |
| CHAT        | `0x01` | Normal chat message         |
| USER_JOINED | `0x02` | A user joined the chat room |
| USER_LEFT   | `0x03` | A user left the chat room   |

---

# 8. JOIN

**Direction:**

```text
Client => Server
```

Requests that the authenticated client join a chat room.

### Payload

The payload contains the room name as a UTF-8 string.

Example:

```text
JOIN
"general"
```

After successfully processing the request:

1. The server adds the client to the room.
2. The server informs the other clients in that room using `MSG / USER_JOINED`.

---

# 9. LEAVE

**Direction:**

```text
Client => Server
```

Requests that the client leave a chat room.

### Payload

The payload contains the room name as a UTF-8 string.

Example:

```text
LEAVE
"general"
```

After successfully processing the request:

1. The server removes the client from the room.
2. The server informs the remaining clients using `MSG / USER_LEFT`.

---

# 10. TERMINATE

**Direction:**

```text
Client <=> Server
```

Used to gracefully close a connection.

### Payload

No payload.

```text
Length = 1
Type   = 0x06
```

### Client termination

The client sends:

```text
TERMINATE
```

The server should:

1. Stop accepting application messages from the client.
2. Clean up the client's session.
3. Close the connection.

### Server termination

The server may send:

```text
TERMINATE
```

to notify the client that the connection is being closed.

The client should:

1. Stop sending new messages.
2. Clean up its connection.
3. Close the socket.

---

# 11. Protocol Flow

A typical connection follows this sequence:

![alt text](./Docs/Final_sequence_diagram.png)

---

# 12. Frame Parsing Rules

The receiver must read frames in two stages.

### Stage 1 — Read length

Read exactly:

```text
4 bytes
```

Decode the value as a `uint32_t`.

### Stage 2 — Read frame

Read exactly:

```text
length bytes
```

The first byte is the message type.

The remaining bytes are the payload.

```text
length bytes
│
├── 1 byte => message type
│
└── remaining bytes => payload
```

The receiver must not assume that a single TCP read contains a complete frame.

---

# 13. Validation

The receiver must validate:

* The length field.
* The frame is large enough to contain a message type.
* The message type is known.
* The payload matches the expected format.
* The frame does not exceed the configured maximum frame size.
* Messages are valid for the client's current state.

For example:

```text
Unauthenticated client
        │
        ├── LOGIN       => allowed
        ├── LOGIN_ACK   => invalid
        ├── MSG         => rejected
        ├── JOIN        => rejected
        └── LEAVE       => rejected
```

After successful login:

```text
Authenticated client
        │
        ├── MSG         => allowed
        ├── JOIN        => allowed
        ├── LEAVE       => allowed
        └── TERMINATE   => allowed
```

---

# 14. Connection State

The server maintains a logical state for each connected client:

![alt text](./Docs/image-2.png)

Invalid state transitions must be rejected by the server.

---

# 15. Error Handling

Malformed or invalid messages must not cause the server to crash.

The server should:

1. Detect the protocol error.
2. Reject the invalid message.
3. Log the error.
4. Decide whether the connection can safely continue.

Malformed frames or frames exceeding the configured maximum size may result in connection termination.

---

# 16. Protocol Constants

The implementation should use constants corresponding to the message types:

```cpp
enum class MessageType : uint8_t {
    LOGIN      = 0x01,
    LOGIN_ACK  = 0x02,
    MSG        = 0x03,
    JOIN       = 0x04,
    LEAVE      = 0x05,
    TERMINATE  = 0x06
};
```

The wire values of these message types are part of the protocol and must not be changed without updating the protocol version.

---

# 17. Design Principle

The protocol separates:

![alt text](./Docs/image-3.png)

TCP is responsible for reliable byte delivery.

The chat protocol is responsible for defining message boundaries, message types, payload formats, and valid client/server behavior.
