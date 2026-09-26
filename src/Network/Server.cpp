#include <iostream>
#include <memory>
#include <array>
#include <vector>
#include <string>
#include <cstdint>
#include <functional>
#include <thread>
#include <map>

#include <asio.hpp>

#include "Network/Server.hpp"
#include "Network/Message.hpp"
#include "Network/Registry.hpp"
#include "Network/Session.hpp"
#include "Network/Logger.hpp"
#include "Network/Database.hpp"

using namespace std;

constexpr uint32_t MAX_FRAME_SIZE = 1024 * 1024; // 1 MB max frame size

static ClientRegistry g_registry;
static DatabaseManager g_db;

// In-memory user credentials database. Future work: real password hashing (e.g. bcrypt/Argon2)
static map<string, string> g_userDb = {
    {"alice", "password123"},
    {"bob", "password123"},
    {"charlie", "password123"}};

void startReadHeader(shared_ptr<Session> session);

void handleLogin(shared_ptr<Session> session, const Message &msg)
{
    vector<uint8_t> ackPayload(1, 0x03); // Default server error

    try
    {
        const auto &rawPayload = msg.getRawPayload();
        size_t offset = 0;
        string username = Message::readString(rawPayload, offset);
        string password = Message::readString(rawPayload, offset);

        if (g_registry.isUsernameLoggedIn(username))
        {
            LOG_ERROR("[Session " << session->getId() << "] Login failed: username '" << username << "' already logged in.");
            ackPayload[0] = 0x02; // Username already logged in
        }
        else
        {
            auto it = g_userDb.find(username);
            bool valid = false;
            if (it != g_userDb.end())
            {
                valid = (it->second == password);
            }
            else
            {
                // Auto-register new users on first login for user convenience
                g_userDb[username] = password;
                valid = true;
            }

            if (valid)
            {
                session->setState(ConnectionState::AUTHENTICATED);
                session->setUsername(username);
                ackPayload[0] = 0x00; // Success
                LOG_INFO("[Session " << session->getId() << "] User '" << username << "' logged in successfully.");
            }
            else
            {
                LOG_ERROR("[Session " << session->getId() << "] Login failed: invalid credentials for '" << username << "'.");
                ackPayload[0] = 0x01; // Invalid credentials
            }
        }
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("[Session " << session->getId() << "] Malformed LOGIN payload: " << e.what());
        ackPayload[0] = 0x03; // Server error
    }

    Message ackMsg(MessageType::LOGIN_ACK, ackPayload);
    session->send(ackMsg);

    if (session->isAuthenticated())
    {
        // Replay last 20 messages from SQLite database to newly logged in user (Step 11)
        auto history = g_db.getLastMessages(20);
        for (const auto &rec : history)
        {
            string histText = rec.sender + ": " + rec.content;
            Message histMsg = Message::createChatMessage("[History] " + histText);
            session->send(histMsg);
        }

        // Broadcast USER_JOINED event to all other clients (Step 7)
        Message joinMsg = Message::createUserJoinedMessage(session->getUsername());
        g_registry.broadcast(session->getId(), joinMsg);
    }
}

void cleanupSession(shared_ptr<Session> session, const string &reason)
{
    uint64_t clientId = session->getId();
    bool wasAuth = session->isAuthenticated();
    string username = session->getUsername();

    session->setState(ConnectionState::TERMINATED);
    g_registry.remove(clientId);

    LOG_INFO("[Session " << clientId << "] Connection closed (" << reason << ").");

    if (wasAuth && !username.empty())
    {
        // Broadcast USER_LEFT event to all remaining clients (Step 7)
        Message leftMsg = Message::createUserLeftMessage(username);
        g_registry.broadcast(clientId, leftMsg);
    }
}

void handleData(shared_ptr<Session> session,
                shared_ptr<vector<uint8_t>> data,
                const asio::error_code &error,
                size_t bytes_read)
{
    uint64_t clientId = session->getId();

    if (error)
    {
        string reason = (error == asio::error::eof || error == asio::error::connection_reset)
                            ? "disconnected"
                            : error.message();
        cleanupSession(session, reason);
        return;
    }

    if (data->empty())
    {
        LOG_ERROR("[Session " << clientId << "] Invalid empty frame");
        cleanupSession(session, "empty frame");
        return;
    }

    try
    {
        uint8_t rawType = (*data)[0];
        MessageType type = static_cast<MessageType>(rawType);
        vector<uint8_t> bodyPayload(data->begin() + 1, data->end());
        Message msg = Message::decodeBody(type, bodyPayload);

        LOG_INFO("[Session " << clientId << "] Received type: " << messageTypeToString(msg.getType()));

        // Connection State Machine enforcement (PROTOCOL.md Section 13 & 14)
        if (session->getState() == ConnectionState::UNAUTHENTICATED)
        {
            if (msg.getType() == MessageType::LOGIN)
            {
                handleLogin(session, msg);
            }
            else if (msg.getType() == MessageType::TERMINATE)
            {
                cleanupSession(session, "client requested terminate");
                return;
            }
            else
            {
                LOG_ERROR("[Session " << clientId << "] Rejected message type "
                          << messageTypeToString(msg.getType()) << ": client unauthenticated.");
            }
        }
        else if (session->getState() == ConnectionState::AUTHENTICATED)
        {
            if (msg.getType() == MessageType::MSG)
            {
                // Save chat message to SQLite database (Step 11)
                if (!msg.getRawPayload().empty())
                {
                    uint8_t subtype = msg.getRawPayload()[0];
                    if (subtype == static_cast<uint8_t>(MsgSubtype::CHAT))
                    {
                        string content(msg.getRawPayload().begin() + 1, msg.getRawPayload().end());
                        // Strip "username: " prefix if present for clean database storage
                        string chatText = content;
                        size_t colonPos = content.find(": ");
                        if (colonPos != string::npos)
                        {
                            chatText = content.substr(colonPos + 2);
                        }
                        g_db.saveMessage(session->getUsername(), chatText);
                    }
                }

                g_registry.broadcast(clientId, msg);
            }
            else if (msg.getType() == MessageType::JOIN)
            {
                string room = msg.getPayload();
                LOG_INFO("[Session " << clientId << "] User '" << session->getUsername() << "' joined room '" << room << "'");
                Message roomJoinedMsg = Message::createUserJoinedMessage(session->getUsername() + " joined room " + room);
                g_registry.broadcast(clientId, roomJoinedMsg);
            }
            else if (msg.getType() == MessageType::LEAVE)
            {
                string room = msg.getPayload();
                LOG_INFO("[Session " << clientId << "] User '" << session->getUsername() << "' left room '" << room << "'");
                Message roomLeftMsg = Message::createUserLeftMessage(session->getUsername() + " left room " + room);
                g_registry.broadcast(clientId, roomLeftMsg);
            }
            else if (msg.getType() == MessageType::TERMINATE)
            {
                cleanupSession(session, "client requested terminate");
                return;
            }
            else if (msg.getType() == MessageType::LOGIN)
            {
                LOG_ERROR("[Session " << clientId << "] Rejected LOGIN: already authenticated.");
            }
        }
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("[Session " << clientId << "] Error processing message: " << e.what());
    }

    if (session->getState() != ConnectionState::TERMINATED)
    {
        startReadHeader(session);
    }
}

void handleHeader(shared_ptr<Session> session,
                  shared_ptr<array<uint8_t, 4>> header,
                  const asio::error_code &error,
                  size_t bytes_read)
{
    uint64_t clientId = session->getId();

    if (error)
    {
        string reason = (error == asio::error::eof || error == asio::error::connection_reset)
                            ? "disconnected"
                            : error.message();
        cleanupSession(session, reason);
        return;
    }

    uint32_t length = 0;
    for (size_t i = 0; i < 4; ++i)
    {
        length = (length << 8) | (*header)[i];
    }

    if (length == 0 || length > MAX_FRAME_SIZE)
    {
        LOG_ERROR("[Session " << clientId << "] Invalid frame length: " << length << " bytes");
        cleanupSession(session, "invalid frame length");
        return;
    }

    auto data = make_shared<vector<uint8_t>>(length);
    asio::async_read(
        *session->getSocket(),
        asio::buffer(*data),
        [session, data](const asio::error_code &error, size_t bytes_read)
        {
            handleData(session, data, error, bytes_read);
        });
}

void startReadHeader(shared_ptr<Session> session)
{
    auto header = make_shared<array<uint8_t, 4>>();
    asio::async_read(
        *session->getSocket(),
        asio::buffer(*header),
        [session, header](const asio::error_code &error, size_t bytes_read)
        {
            handleHeader(session, header, error, bytes_read);
        });
}

void startAccept(asio::ip::tcp::acceptor &acceptor, asio::io_context &io)
{
    auto socket = make_shared<asio::ip::tcp::socket>(io);
    acceptor.async_accept(
        *socket,
        [&acceptor, &io, socket](const asio::error_code &error)
        {
            if (!error)
            {
                auto session = g_registry.add(socket);
                LOG_INFO("[Session " << session->getId() << "] Connected from " << socket->remote_endpoint());
                startReadHeader(session);
            }
            else
            {
                LOG_ERROR("Accept error: " << error.message());
            }

            // Immediately post next accept
            startAccept(acceptor, io);
        });
}

void server()
{
    asio::io_context io;
    asio::ip::tcp::endpoint endpoint(asio::ip::tcp::v4(), 8080);
    asio::ip::tcp::acceptor acceptor(io, endpoint);
    acceptor.set_option(asio::ip::tcp::acceptor::reuse_address(true));

    g_db.init("chat_history.db");

    LOG_INFO("Server listening on port 8080 with 4 thread workers and SQLite history persistence...");

    startAccept(acceptor, io);

    vector<thread> workers;
    for (int i = 0; i < 4; ++i)
    {
        workers.emplace_back([&io]() { io.run(); });
    }

    for (auto &t : workers)
    {
        if (t.joinable())
        {
            t.join();
        }
    }
}
