#include <iostream>
#include <string>

#include "Network/Server.hpp"
#include "Network/Client.hpp"

int main(int argc, char *argv[])
{
    if (argc != 2)
    {
        std::cerr << "Usage: " << argv[0] << " <server|client>\n";
        return 1;
    }

    std::string mode = argv[1];

    if (mode == "server")
    {
        server();
    }
    else if (mode == "client")
    {
        client();
    }
    else
    {
        std::cerr << "Invalid mode: " << mode << "\n";
        std::cerr << "Usage: " << argv[0] << " <server|client>\n";
        return 1;
    }

    return 0;
}