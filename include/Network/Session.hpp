#pragma once

#include <memory>
#include <string>
#include <cstdint>
#include <asio.hpp>
#include "Network/Message.hpp"

enum class ConnectionState
{
    UNAUTHENTICATED,
    AUTHENTICATED,
    TERMINATED
};

class Session : public std::enable_shared_from_this<Session>
{
private:
    uint64_t id_;
    std::shared_ptr<asio::ip::tcp::socket> socket_;
    std::string username_;
    ConnectionState state_{ConnectionState::UNAUTHENTICATED};

public:
    Session(uint64_t id, std::shared_ptr<asio::ip::tcp::socket> socket)
        : id_(id), socket_(socket) {}

    uint64_t getId() const { return id_; }
    std::shared_ptr<asio::ip::tcp::socket> getSocket() const { return socket_; }

    std::string getUsername() const { return username_; }
    void setUsername(const std::string &name) { username_ = name; }

    ConnectionState getState() const { return state_; }
    void setState(ConnectionState s) { state_ = s; }

    bool isAuthenticated() const { return state_ == ConnectionState::AUTHENTICATED; }

    void send(const Message &msg)
    {
        auto buffer = std::make_shared<std::vector<uint8_t>>(msg.encode());
        auto self = shared_from_this();
        asio::async_write(
            *socket_,
            asio::buffer(*buffer),
            [self, buffer](const asio::error_code &ec, size_t) {
                if (ec)
                {
                    // Write error, session read loop will handle disconnect
                }
            });
    }
};
