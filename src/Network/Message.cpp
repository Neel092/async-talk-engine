#include "Network/Message.hpp"

#include <arpa/inet.h>
#include <cstring>
#include <stdexcept>

Message::Message(const std::string &data)
{
    payload.assign(data.begin(), data.end());
}

std::vector<uint8_t> Message::encode() const
{
    uint32_t length = static_cast<uint32_t>(payload.size());

    uint32_t networkLength = htonl(length);

    std::vector<uint8_t> encoded(
        sizeof(uint32_t) + payload.size());

    // Copy length
    std::memcpy(
        encoded.data(),
        &networkLength,
        sizeof(networkLength));

    // Copy payload
    std::memcpy(
        encoded.data() + sizeof(uint32_t),
        payload.data(),
        payload.size());

    return encoded;
}

Message Message::decode(const std::vector<uint8_t> &data)
{
    if (data.size() < sizeof(uint32_t))
    {
        throw std::runtime_error("Invalid message");
    }

    uint32_t networkLength;

    std::memcpy(
        &networkLength,
        data.data(),
        sizeof(networkLength));

    uint32_t length = ntohl(networkLength);

    if (data.size() < sizeof(uint32_t) + length)
    {
        throw std::runtime_error("Incomplete message");
    }

    Message message;

    message.payload.assign(
        data.begin() + sizeof(uint32_t),
        data.begin() + sizeof(uint32_t) + length);

    return message;
}

std::string Message::getPayload() const
{
    return std::string(
        payload.begin(),
        payload.end());
}