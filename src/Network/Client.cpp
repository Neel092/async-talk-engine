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

        cout << "\r[Received - " << messageTypeToString(msg.getType()) << "]: "
             << msg.getPayload() << endl
             << "> " << flush;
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
    cout << "Enter username: ";
    string username;
    if (!getline(cin, username) || username.empty())
    {
        username = "User";
    }

    // Start async reading loop
    clientReadHeader(socket);

    // Run io_context in a background thread so stdin doesn't block incoming network frames
    thread ioThread([&io]() { io.run(); });

    cout << "Logged in as '" << username << "'. Type messages below (/quit to exit):\n> " << flush;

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
        Message msg(MessageType::MSG, formattedMsg);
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