#include "Network/Message.hpp"

#include <arpa/inet.h>
#include <cstring>
#include <stdexcept>

std::string messageTypeToString(MessageType type)
{
    switch (type)
    {
    case MessageType::LOGIN:
        return "LOGIN";
    case MessageType::LOGIN_ACK:
        return "LOGIN_ACK";
    case MessageType::MSG:
        return "MSG";
    case MessageType::JOIN:
        return "JOIN";
    case MessageType::LEAVE:
        return "LEAVE";
    case MessageType::TERMINATE:
        return "TERMINATE";
    default:
        return "UNKNOWN";
    }
}

Message::Message(MessageType type, const std::vector<uint8_t> &data)
    : type(type), payload(data)
{
}

Message::Message(MessageType type, const std::string &data)
    : type(type), payload(data.begin(), data.end())
{
}

Message::Message(const std::string &data)
    : type(MessageType::MSG), payload(data.begin(), data.end())
{
}

std::vector<uint8_t> Message::encode() const
{
    uint32_t length = static_cast<uint32_t>(1 + payload.size());
    uint32_t networkLength = htonl(length);

    std::vector<uint8_t> encoded(sizeof(uint32_t) + 1 + payload.size());

    // Copy length (4 bytes)
    std::memcpy(encoded.data(), &networkLength, sizeof(networkLength));

    // Copy type (1 byte)
    encoded[sizeof(uint32_t)] = static_cast<uint8_t>(type);

    // Copy payload (N bytes)
    if (!payload.empty())
    {
        std::memcpy(encoded.data() + sizeof(uint32_t) + 1, payload.data(), payload.size());
    }

    return encoded;
}

Message Message::decode(const std::vector<uint8_t> &data)
{
    if (data.size() < sizeof(uint32_t))
    {
        throw std::runtime_error("Invalid message: header incomplete");
    }

    uint32_t networkLength;
    std::memcpy(&networkLength, data.data(), sizeof(networkLength));
    uint32_t length = ntohl(networkLength);

    if (length < 1)
    {
        throw std::runtime_error("Invalid message: length too small");
    }

    if (data.size() < sizeof(uint32_t) + length)
    {
        throw std::runtime_error("Incomplete payload");
    }

    uint8_t rawType = data[sizeof(uint32_t)];
    if (rawType < 0x01 || rawType > 0x06)
    {
        throw std::runtime_error("Invalid message type");
    }

    MessageType type = static_cast<MessageType>(rawType);
    std::vector<uint8_t> bodyPayload(
        data.begin() + sizeof(uint32_t) + 1,
        data.begin() + sizeof(uint32_t) + length);

    return Message(type, bodyPayload);
}

Message Message::decodeBody(MessageType type, const std::vector<uint8_t> &bodyPayload)
{
    return Message(type, bodyPayload);
}

std::string Message::getPayload() const
{
    return std::string(payload.begin(), payload.end());
}

void Message::setPayload(const std::string &data)
{
    payload.assign(data.begin(), data.end());
}

void Message::setPayload(const std::vector<uint8_t> &data)
{
    payload = data;
}

void Message::appendString(std::vector<uint8_t> &buf, const std::string &str)
{
    if (str.size() > 65535)
    {
        throw std::invalid_argument("String too long for uint16_t length prefix");
    }
    uint16_t len = htons(static_cast<uint16_t>(str.size()));
    const uint8_t *p = reinterpret_cast<const uint8_t *>(&len);
    buf.push_back(p[0]);
    buf.push_back(p[1]);
    buf.insert(buf.end(), str.begin(), str.end());
}

std::string Message::readString(const std::vector<uint8_t> &buf, size_t &offset)
{
    if (offset + 2 > buf.size())
    {
        throw std::runtime_error("Truncated string length prefix");
    }
    uint16_t len;
    std::memcpy(&len, buf.data() + offset, sizeof(len));
    len = ntohs(len);
    offset += 2;

    if (offset + len > buf.size())
    {
        throw std::runtime_error("Truncated string payload");
    }

    std::string str(reinterpret_cast<const char *>(buf.data() + offset), len);
    offset += len;
    return str;
}