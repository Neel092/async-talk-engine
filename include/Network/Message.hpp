#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>

enum class MessageType : uint8_t
{
    LOGIN = 0x01,
    LOGIN_ACK = 0x02,
    MSG = 0x03,
    JOIN = 0x04,
    LEAVE = 0x05,
    TERMINATE = 0x06
};


enum class MsgSubtype : uint8_t
{
    CHAT = 0x01,
    USER_JOINED = 0x02,
    USER_LEFT = 0x03
};

std::string messageTypeToString(MessageType type);


class Message
{
private:
    MessageType type{MessageType::MSG};
    std::vector<uint8_t> payload;

public:
    Message() = default;

    explicit Message(MessageType type, const std::vector<uint8_t> &data);

    explicit Message(MessageType type, const std::string &data = "");

    explicit Message(const std::string &data);

    MessageType getType() const { return type; }
    void setType(MessageType t) { type = t; }

    const std::vector<uint8_t> &getRawPayload() const { return payload; }
    std::string getPayload() const;
    void setPayload(const std::string &data);
    void setPayload(const std::vector<uint8_t> &data);

    std::vector<uint8_t> encode() const;

    static Message decode(const std::vector<uint8_t> &data);

    static Message decodeBody(MessageType type, const std::vector<uint8_t> &bodyPayload);

    static void appendString(std::vector<uint8_t> &buf, const std::string &str);
    static std::string readString(const std::vector<uint8_t> &buf, size_t &offset);

    static Message createChatMessage(const std::string &text)
    {
        std::vector<uint8_t> data;
        data.push_back(static_cast<uint8_t>(MsgSubtype::CHAT));
        data.insert(data.end(), text.begin(), text.end());
        return Message(MessageType::MSG, data);
    }

    static Message createUserJoinedMessage(const std::string &username)
    {
        std::vector<uint8_t> data;
        data.push_back(static_cast<uint8_t>(MsgSubtype::USER_JOINED));
        data.insert(data.end(), username.begin(), username.end());
        return Message(MessageType::MSG, data);
    }

    static Message createUserLeftMessage(const std::string &username)
    {
        std::vector<uint8_t> data;
        data.push_back(static_cast<uint8_t>(MsgSubtype::USER_LEFT));
        data.insert(data.end(), username.begin(), username.end());
        return Message(MessageType::MSG, data);
    }
};