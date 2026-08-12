#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <iostream>
#include <asio.hpp>
using namespace std;

#include "Network/Server.hpp"
#include "Network/tpool.hpp"

void Process(void *arg)
{
    int client_fd = *(int *)arg;
    delete (int *)arg;

    asio::io_context io;              // I/O Engine, manages every networking things. it is like a middleware b/w OS and client
    asio::ip::tcp::socket socket(io); // socket is a communication channel b/w client and server
    socket.assign(asio::ip::tcp::v4(), client_fd);

    char buffer[1025];
    char response[100];

    while (1)
    {
        memset(buffer, 0, sizeof(buffer));

        //  Read data
        asio::error_code error;
        size_t bytes =

            socket.read_some( // returns the number of bytes read from the socket

                asio::buffer(buffer, 1024),
                error

            );

        if (error)
        {
            if (error == asio::error::eof)
            {
                printf("Client disconnected.\n");
            }
            else
            {
                printf("Error reading from client: %s\n", error.message().c_str());
            }
            break;
        }

        buffer[bytes] = '\0';

        //  Exit condition
        if (buffer[0] == 'Q' || buffer[0] == 'q')
        {
            printf("Client exited gracefully.\n");
            break;
        }

        printf("Received from client: %s\n", buffer);

        asio::error_code err;
        asio::write(socket, asio::buffer(response, strlen(response)), err);
        if (err)
        {
            printf("Write error: %s\n", err.message().c_str());
            break;
        }
    }

    // exit client
    asio::error_code ec;
    socket.close(ec);
    printf("Connection closed.\n");
}

void server()
{
    // Event Manager
    asio::io_context io;

    // Create Endpoint
    asio::ip::tcp::endpoint endpoint( // used to connect with  server for the client
        asio::ip::tcp::v4(),
        8080);

    // Creating acceptor
    asio::ip::tcp::acceptor acceptor( // acceptor used to accept the connection from the client
        io,
        endpoint);

    cout << "Server Started" << endl;

    printf("Server running...\n");

    threadpool_t pool(4);

    while (1)
    {
        // Accepting client
        asio::ip::tcp::socket socket(io); // this socket created for each client to communicate with server

        cout << "Waiting for Client" << endl;

        acceptor.accept(socket);

        // Linux identifies sockets using an integer.
        // eg:- socket 1 , socket 2, socket 3 etc
        // so native_handle returns the integer value of the socket

        int *client_fd = new int(socket.native_handle());
        if (*client_fd < 0)
        {
            printf("Error accepting client connection.\n");
            delete client_fd;
            continue;
        }

        printf("New Client connected...\n");

        // create thread
        pool.submit(Process, client_fd);
        /*
            thread_id => identify the client
            Process => which fun to run
            Client_fd => data to process
        */

        socket.release();
    }
    // threadpool_destory
}
