#include <iostream>
#include <memory>
#include <array>
#include <vector>
#include <string>
#include <cstdint>
#include <functional>

#include <asio.hpp>

#include "Network/Server.hpp"

using namespace std;

// Maxi frame sz we allow
// 1 MB
constexpr uint32_t MAX_FRAME_SIZE = 1024 * 1024;

// Handle completed data read

void handleData(shared_ptr<asio::ip::tcp::socket> socket, shared_ptr<vector<uint8_t>> data,
                const asio::error_code &error, size_t bytes_read)
{
    if (error)
    {
        cerr << "Data read error: " << error.message() << endl;
        return;
    }

    cout << "Data received: " << bytes_read << " bytes" << endl;

    // Atleast one byte is required for msg type

    if (data->empty())
    {
        cerr << "Invalid frame, missing msg type" << endl;
        return;
    }

    // first byte = msg type
    uint8_t type = (*data)[0];

    cout << "Msg type: " << static_cast<int>(type) << endl;

    // Remaining bytes = payload
    string payload(data->begin() + 1, data->end());

    cout << "Payload: " << payload << endl;

    cout << "Complete message received from client." << endl;
}

// Handle completed header read

void handleHeader(shared_ptr<asio::ip::tcp::socket> socket, shared_ptr<array<uint8_t, 4>> header,
                  const asio::error_code &error, size_t bytes_read)
{
    if (error)
    {
        cerr << "Header read error: " << error.message() << endl;
        return;
    }

    cout << "Header received: " << bytes_read << " bytes" << endl;

    // Decode 4byte network order lgth to host order

    uint32_t length = 0;

    for (size_t i = 0; i < 4; ++i)
    {
        length = (length << 8) | (*header)[i];
    }

    cout << "Frame length: " << length << " bytes" << endl;

    // Validate frame length

    if (length == 0)
    {
        cerr << "Invalid frame, length cannot be zero" << endl;
        return;
    }

    if (length > MAX_FRAME_SIZE)
    {
        cerr << "Invalid frame,frame too large" << endl;
        return;
    }

    // Create buffer for Type + Payload

    auto data =
        make_shared<vector<uint8_t>>(length);

    // Read type + Payload

    asio::async_read(
        *socket,
        asio::buffer(*data),
        [socket, data](
            const asio::error_code &error,
            size_t bytes_read)
        {
            handleData(
                socket,
                data,
                error,
                bytes_read);
        });
}

// Handle completed client connection

void handleAccept(shared_ptr<asio::ip::tcp::socket> socket, const asio::error_code &error)
{
    if (error)
    {
        cerr << "Accept error: " << error.message() << endl;
        return;
    }

    cout << "Client connected!" << endl;

    // Create 4byte header buffer

    auto header =
        make_shared<array<uint8_t, 4>>();

    // Read the header

    asio::async_read(
        *socket,
        asio::buffer(*header),
        [socket, header](
            const asio::error_code &error,
            size_t bytes_read)
        {
            handleHeader(
                socket,
                header,
                error,
                bytes_read);
        });
}

// Server

void server()
{
    // Create ASIO event context
    asio::io_context io;

    // Define where server listens
    asio::ip::tcp::endpoint endpoint(
        asio::ip::tcp::v4(),
        8080);

    // Create listening socket
    asio::ip::tcp::acceptor acceptor(
        io,
        endpoint);

    // Create socket for incoming client
    auto socket =
        make_shared<asio::ip::tcp::socket>(io);

    cout << "Waiting for client..." << endl;

    // Accept client async
    acceptor.async_accept(
        *socket,
        [socket](
            const asio::error_code &error)
        {
            handleAccept(
                socket,
                error);
        });

    // Start ASIO event loop
    io.run();
}