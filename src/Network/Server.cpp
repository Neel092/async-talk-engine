#include <iostream>
#include <asio.hpp>
using namespace std;

#include "Network/Server.hpp"

void server()
{
    // Create ASIO event context
    asio::io_context io;

    // Define where server listens
    asio::ip::tcp::endpoint endpoint(
        asio::ip::tcp::v4(),
        8080);

    // Create listening socket
    asio::ip::tcp::acceptor acceptor(io, endpoint);

    //  Create socket for incoming client
    asio::ip::tcp::socket socket(io);

    //  Wait for one client
    cout << "Waiting for client to connect..." << endl;
    acceptor.accept(socket);

    // connection successful
    cout << "Client connected!" << endl;
}