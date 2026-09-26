#include <iostream>
#include <memory>
#include <array>
#include <vector>
#include <string>
#include <cstdint>
#include <functional>
#include <thread>

#include <asio.hpp>

#include "Network/Server.hpp"
#include "Network/Message.hpp"
#include "Network/Registry.hpp"

using namespace std;

constexpr uint32_t MAX_FRAME_SIZE = 1024 * 1024; // 1 MB max frame size

static ClientRegistry g_registry;

void startReadHeader(uint64_t clientId, shared_ptr<asio::ip::tcp::socket> socket);

void handleData(uint64_t clientId,
                shared_ptr<asio::ip::tcp::socket> socket,
                shared_ptr<vector<uint8_t>> data,
                const asio::error_code &error,
                size_t bytes_read)
{
    if (error)
    {
        if (error == asio::error::eof || error == asio::error::connection_reset)
        {
            cout << "[Client " << clientId << "] Disconnected." << endl;
        }
        else
        {
            cerr << "[Client " << clientId << "] Data read error: " << error.message() << endl;
        }
        g_registry.remove(clientId);
        return;
    }

    if (data->empty())
    {
        cerr << "[Client " << clientId << "] Invalid frame, missing msg type" << endl;
        g_registry.remove(clientId);
        return;
    }

    try
    {
        uint8_t rawType = (*data)[0];
        MessageType type = static_cast<MessageType>(rawType);
        vector<uint8_t> bodyPayload(data->begin() + 1, data->end());
        Message msg = Message::decodeBody(type, bodyPayload);

        cout << "[Client " << clientId << "] Received type: " << messageTypeToString(msg.getType())
             << " (" << static_cast<int>(msg.getType()) << ")"
             << ", payload: " << msg.getPayload() << endl;

        // Step 3: Broadcast MSG type to all other clients
        if (msg.getType() == MessageType::MSG)
        {
            g_registry.broadcast(clientId, msg);
        }
    }
    catch (const std::exception &e)
    {
        cerr << "[Client " << clientId << "] Error decoding message: " << e.what() << endl;
    }

    // Continue reading next header from this client
    startReadHeader(clientId, socket);
}

void handleHeader(uint64_t clientId,
                  shared_ptr<asio::ip::tcp::socket> socket,
                  shared_ptr<array<uint8_t, 4>> header,
                  const asio::error_code &error,
                  size_t bytes_read)
{
    if (error)
    {
        if (error == asio::error::eof || error == asio::error::connection_reset)
        {
            cout << "[Client " << clientId << "] Disconnected." << endl;
        }
        else
        {
            cerr << "[Client " << clientId << "] Header read error: " << error.message() << endl;
        }
        g_registry.remove(clientId);
        return;
    }

    uint32_t length = 0;
    for (size_t i = 0; i < 4; ++i)
    {
        length = (length << 8) | (*header)[i];
    }

    if (length == 0 || length > MAX_FRAME_SIZE)
    {
        cerr << "[Client " << clientId << "] Invalid frame length: " << length << " bytes" << endl;
        g_registry.remove(clientId);
        return;
    }

    auto data = make_shared<vector<uint8_t>>(length);
    asio::async_read(
        *socket,
        asio::buffer(*data),
        [clientId, socket, data](const asio::error_code &error, size_t bytes_read)
        {
            handleData(clientId, socket, data, error, bytes_read);
        });
}

void startReadHeader(uint64_t clientId, shared_ptr<asio::ip::tcp::socket> socket)
{
    auto header = make_shared<array<uint8_t, 4>>();
    asio::async_read(
        *socket,
        asio::buffer(*header),
        [clientId, socket, header](const asio::error_code &error, size_t bytes_read)
        {
            handleHeader(clientId, socket, header, error, bytes_read);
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
                uint64_t clientId = g_registry.add(socket);
                cout << "[Client " << clientId << "] Connected from " << socket->remote_endpoint() << endl;
                startReadHeader(clientId, socket);
            }
            else
            {
                cerr << "Accept error: " << error.message() << endl;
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

    cout << "Server listening on port 8080 with 4 thread workers..." << endl;

    startAccept(acceptor, io);

    // Thread pool of 4 workers running io.run()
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