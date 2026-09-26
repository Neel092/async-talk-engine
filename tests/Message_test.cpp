#include "Network/Message.hpp"

#include <cassert>
#include <iostream>
using namespace std;

void testNormalMessage()
{
    Message original(MessageType::MSG, "Hello AsyncTalk!");

    auto encoded = original.encode();

    Message decoded = Message::decode(encoded);

    assert(decoded.getType() == MessageType::MSG);
    assert(decoded.getPayload() == "Hello AsyncTalk!");

    cout << "Normal message encode/decode test passed!" << endl;
}

void testEmptyMessage()
{
    Message original(MessageType::MSG, "");

    auto encoded = original.encode();

    Message decoded = Message::decode(encoded);

    assert(decoded.getType() == MessageType::MSG);
    assert(decoded.getPayload() == "");

    cout << "Empty message encode/decode test passed!" << endl;
}

void testLongMessage()
{
    string longPayload(10000, 'A'); // 10,000 'A's
    Message original(MessageType::MSG, longPayload);

    auto encoded = original.encode();

    Message decoded = Message::decode(encoded);

    assert(decoded.getType() == MessageType::MSG);
    assert(decoded.getPayload() == longPayload);

    cout << "Long message encode/decode test passed!" << endl;
}

void testInvalidMessage()
{
    vector<uint8_t> invalidData = {0x00, 0x00, 0x00}; // Incomplete length header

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
    // Length byte = 5 (1 byte type + 4 bytes payload expected), but only 0x03 (type) + 'H', 'e', 'l' provided
    vector<uint8_t> incompleteData = {0x00, 0x00, 0x00, 0x05, 0x03, 'H', 'e', 'l'};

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

void testMessageTypeAndStringPacking()
{
    vector<uint8_t> buf;
    Message::appendString(buf, "user1");
    Message::appendString(buf, "pass123");

    size_t offset = 0;
    string user = Message::readString(buf, offset);
    string pass = Message::readString(buf, offset);

    assert(user == "user1");
    assert(pass == "pass123");
    assert(offset == buf.size());

    Message loginMsg(MessageType::LOGIN, buf);
    auto encoded = loginMsg.encode();
    Message decoded = Message::decode(encoded);

    assert(decoded.getType() == MessageType::LOGIN);
    assert(decoded.getRawPayload() == buf);

    cout << "MessageType & String packing test passed!" << endl;
}

int main()
{
    testNormalMessage();
    testEmptyMessage();
    testLongMessage();
    testInvalidMessage();
    testIncompletePayload();
    testMessageTypeAndStringPacking();

    cout << "All Messages tests passed!" << endl;

    return 0;
}