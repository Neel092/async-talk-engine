#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Message
{
private:
    std::vector<uint8_t> payload;

public:
    Message() = default;

    explicit Message(const std::string &data);

    std::vector<uint8_t> encode() const;

    static Message decode(const std::vector<uint8_t> &data);

    std::string getPayload() const;
};