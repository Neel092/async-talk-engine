#pragma once

#include <memory>
#include <map>
#include <mutex>
#include <vector>
#include <cstdint>
#include <asio.hpp>

#include "Network/Message.hpp"

class ClientRegistry
{
private:
    std::mutex mutex_;
    uint64_t next_id_{1};
    std::map<uint64_t, std::shared_ptr<asio::ip::tcp::socket>> clients_;

public:
    ClientRegistry() = default;

    uint64_t add(std::shared_ptr<asio::ip::tcp::socket> socket)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        uint64_t id = next_id_++;
        clients_[id] = socket;
        return id;
    }

    void remove(uint64_t id)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        clients_.erase(id);
    }

    size_t size()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return clients_.size();
    }

    void broadcast(uint64_t sender_id, const Message &msg)
    {
        auto encoded = std::make_shared<std::vector<uint8_t>>(msg.encode());
        std::vector<std::shared_ptr<asio::ip::tcp::socket>> targets;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto &[id, socket] : clients_)
            {
                if (id != sender_id)
                {
                    targets.push_back(socket);
                }
            }
        }

        for (auto &socket : targets)
        {
            asio::async_write(
                *socket,
                asio::buffer(*encoded),
                [encoded](const asio::error_code &ec, size_t)
                {
                    if (ec)
                    {
                        // Write error, socket cleanup handled by read loop
                    }
                });
        }
    }
};
