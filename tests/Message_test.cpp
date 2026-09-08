#include "Network/Message.hpp"

#include <cassert>
#include <iostream>
using namespace std;

void testNormalMessage()
{
    Message original("Hello AsyncTalk!");

    auto encoded = original.encode();

    Message decoded = Message::decode(encoded);

    assert(decoded.getPayload() == "Hello AsyncTalk!");

    cout << "Normal message encode/decode test passed!" << endl;
}

void testEmptyMessage()
{
    Message original("");

    auto encoded = original.encode();

    Message decoded = Message::decode(encoded);

    assert(decoded.getPayload() == "");

    cout << "Empty message encode/decode test passed!" << endl;
}

void testLongMessage()
{
    string longPayload(10000, 'A'); // 10,000 'A's
    Message original(longPayload);

    auto encoded = original.encode();

    Message decoded = Message::decode(encoded);

    assert(decoded.getPayload() == longPayload);

    cout << "Long message encode/decode test passed!" << endl;
}

void testInvalidMessage()
{
    vector<uint8_t> invalidData = {0x00, 0x00, 0x00}; // Incomplete length

    try
    {
        Message decoded = Message::decode(invalidData);
        assert(false); // Should not reach here
    }
    catch (const std::runtime_error &e)
    {
        cout << "Invalid message decode test passed!" << endl;
    }
}

void testIncompletePayload()
{
    vector<uint8_t> incompleteData = {0x00, 0x00, 0x00, 0x05, 'H', 'e', 'l'}; // Length says 5, but only 3 bytes of payload

    // here first field is length of payload and second field is payload itself. so here length is 5 but only 3 bytes of payload is given. so it should throw an error.
    try
    {
        Message decoded = Message::decode(incompleteData);
        assert(false); // Should not reach here
    }
    catch (const std::runtime_error &e)
    {
        cout << "Incomplete payload decode test passed!" << endl;
    }
}

int main()
{

    testNormalMessage();
    testEmptyMessage();
    testLongMessage();
    testInvalidMessage();
    testIncompletePayload();

    cout << "All Messages tests passed!" << endl;

    return 0;
}