#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <asio.hpp>
#include <iostream>

using namespace std;

void client()
{
    asio::io_context io;              // I/O Engine, manages every networking things. it is like a middleware b/w OS and client
    asio::ip::tcp::socket socket(io); // socket is a communication channel b/w client and server

    asio::ip::tcp::endpoint endpoint(
        asio::ip::make_address("127.0.0.1"),
        8080);

    socket.connect(endpoint);
    cout << "Connected to server\n";
}