#include <iostream>
#include <string>
using namespace std;
#include "Network/Server.hpp"
#include "Network/Client.hpp"

int main(int argc, char *argv[])
{
    if (argc != 2)
    {
        cout << "Usage: " << argv[0] << " <server|client>\n";
        return 1;
    }

    string mode = argv[1];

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
        cout << "Invalid mode: " << mode << "\n";
        cout << "Usage: " << argv[0] << " <server|client>\n";
        return 1;
    }

    return 0;
}