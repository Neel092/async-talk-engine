#include <asio.hpp>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "Network/Client.hpp"
#include "Network/Message.hpp"

using namespace std;

constexpr uint32_t MAX_FRAME_SIZE = 1024 * 1024;

void clientReadHeader(shared_ptr<asio::ip::tcp::socket> socket);

void clientReadData(shared_ptr<asio::ip::tcp::socket> socket, shared_ptr<vector<uint8_t>> data)
{
    if (data->empty())
    {
        return;
    }

    try
    {
        uint8_t rawType = (*data)[0];
        MessageType type = static_cast<MessageType>(rawType);
        vector<uint8_t> bodyPayload(data->begin() + 1, data->end());
        Message msg = Message::decodeBody(type, bodyPayload);

        if (msg.getType() == MessageType::MSG && !msg.getRawPayload().empty())
        {
            uint8_t subtype = msg.getRawPayload()[0];
            string content(msg.getRawPayload().begin() + 1, msg.getRawPayload().end());

            if (subtype == static_cast<uint8_t>(MsgSubtype::USER_JOINED))
            {
                cout << "\r*** User " << content << " joined the chat ***\n> " << flush;
            }
            else if (subtype == static_cast<uint8_t>(MsgSubtype::USER_LEFT))
            {
                cout << "\r*** User " << content << " left the chat ***\n> " << flush;
            }
            else // CHAT (0x01) or standard
            {
                cout << "\r" << content << "\n> " << flush;
            }
        }
        else
        {
            cout << "\r[" << messageTypeToString(msg.getType()) << "]: "
                 << msg.getPayload() << "\n> " << flush;
        }
    }
    catch (const std::exception &e)
    {
        cerr << "\r[Client] Error decoding frame: " << e.what() << endl
             << "> " << flush;
    }

    clientReadHeader(socket);
}


void clientReadHeader(shared_ptr<asio::ip::tcp::socket> socket)
{
    auto header = make_shared<array<uint8_t, 4>>();
    asio::async_read(
        *socket,
        asio::buffer(*header),
        [socket, header](const asio::error_code &ec, size_t)
        {
            if (ec)
            {
                if (ec != asio::error::operation_aborted)
                {
                    cout << "\r[Client] Disconnected from server." << endl;
                }
                return;
            }

            uint32_t length = 0;
            for (size_t i = 0; i < 4; ++i)
            {
                length = (length << 8) | (*header)[i];
            }

            if (length == 0 || length > MAX_FRAME_SIZE)
            {
                cerr << "\r[Client] Invalid frame length received." << endl;
                return;
            }

            auto data = make_shared<vector<uint8_t>>(length);
            asio::async_read(
                *socket,
                asio::buffer(*data),
                [socket, data](const asio::error_code &ecData, size_t)
                {
                    if (!ecData)
                    {
                        clientReadData(socket, data);
                    }
                });
        });
}

void client()
{
    asio::io_context io;
    auto socket = make_shared<asio::ip::tcp::socket>(io);

    asio::ip::tcp::endpoint endpoint(asio::ip::make_address("127.0.0.1"), 8080);

    asio::error_code ec;
    socket->connect(endpoint, ec);
    if (ec)
    {
        cerr << "Failed to connect to server: " << ec.message() << endl;
        return;
    }

    cout << "Connected to server at 127.0.0.1:8080\n";
    cout << "Username: " << flush;
    string username;
    if (!getline(cin, username) || username.empty())
    {
        username = "alice";
    }

    cout << "Password: " << flush;
    string password;
    if (!getline(cin, password) || password.empty())
    {
        password = "password123";
    }

    // Prepare and send LOGIN message (PROTOCOL.md Section 5)
    vector<uint8_t> loginPayload;
    Message::appendString(loginPayload, username);
    Message::appendString(loginPayload, password);

    Message loginMsg(MessageType::LOGIN, loginPayload);
    auto loginEncoded = loginMsg.encode();
    asio::write(*socket, asio::buffer(loginEncoded), ec);
    if (ec)
    {
        cerr << "Failed to send LOGIN message: " << ec.message() << endl;
        return;
    }

    // Read LOGIN_ACK synchronously before starting async thread (PROTOCOL.md Section 6)
    array<uint8_t, 4> headerBuf;
    asio::read(*socket, asio::buffer(headerBuf), ec);
    if (ec)
    {
        cerr << "Failed to read LOGIN_ACK header: " << ec.message() << endl;
        return;
    }

    uint32_t ackLen = 0;
    for (size_t i = 0; i < 4; ++i)
    {
        ackLen = (ackLen << 8) | headerBuf[i];
    }

    vector<uint8_t> ackBody(ackLen);
    asio::read(*socket, asio::buffer(ackBody), ec);
    if (ec || ackBody.empty())
    {
        cerr << "Failed to read LOGIN_ACK body: " << ec.message() << endl;
        return;
    }

    uint8_t ackType = ackBody[0];
    if (ackType != static_cast<uint8_t>(MessageType::LOGIN_ACK))
    {
        cerr << "Unexpected response type: " << static_cast<int>(ackType) << endl;
        return;
    }

    uint8_t status = (ackBody.size() > 1) ? ackBody[1] : 0x03;
    if (status == 0x00)
    {
        cout << ">>> Login successful as '" << username << "'! <<<\n";
    }
    else if (status == 0x01)
    {
        cerr << ">>> Login failed: Invalid credentials. <<<\n";
        return;
    }
    else if (status == 0x02)
    {
        cerr << ">>> Login failed: User already logged in. <<<\n";
        return;
    }
    else
    {
        cerr << ">>> Login failed: Server error. <<<\n";
        return;
    }

    // Start async reading loop
    clientReadHeader(socket);

    // Run io_context in background thread
    thread ioThread([&io]() { io.run(); });

    cout << "Type chat messages below (/quit to exit):\n> " << flush;

    string line;
    while (getline(cin, line))
    {
        if (line == "/quit" || line == "/exit")
        {
            Message termMsg(MessageType::TERMINATE, "");
            auto encoded = make_shared<vector<uint8_t>>(termMsg.encode());
            asio::write(*socket, asio::buffer(*encoded), ec);
            break;
        }

        if (line.empty())
        {
            cout << "> " << flush;
            continue;
        }

        string formattedMsg = username + ": " + line;
        Message msg = Message::createChatMessage(formattedMsg);
        auto encoded = make_shared<vector<uint8_t>>(msg.encode());


        // Send message to server
        asio::post(io, [socket, encoded]()
                   {
                       asio::async_write(*socket, asio::buffer(*encoded), [](const asio::error_code &writeEc, size_t) {
                           if (writeEc)
                           {
                               cerr << "\n[Client] Send error: " << writeEc.message() << endl;
                           }
                       });
                   });

        cout << "> " << flush;
    }

    // Cleanup
    asio::error_code shutdownEc;
    socket->shutdown(asio::ip::tcp::socket::shutdown_both, shutdownEc);
    socket->close(shutdownEc);
    io.stop();
    if (ioThread.joinable())
    {
        ioThread.join();
    }
    cout << "Client exited." << endl;
}