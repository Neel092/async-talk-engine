#include "Network/Message.hpp"

#include <cassert>
#include <iostream>
using namespace std;

int main()
{
    Message original("Hello AsyncTalk!");

    auto encoded = original.encode();

    Message decoded = Message::decode(encoded);

    assert(decoded.getPayload() == "Hello AsyncTalk!");

    cout << "Message encode/decode test passed!" << endl;

    return 0;
}