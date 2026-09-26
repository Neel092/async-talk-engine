#pragma once

#include <memory>
#include <map>
#include <mutex>
#include <vector>
#include <cstdint>
#include <string>
#include <asio.hpp>

#include "Network/Message.hpp"
#include "Network/Session.hpp"

class ClientRegistry
{
private:
    std::mutex mutex_;
    uint64_t next_id_{1};
    std::map<uint64_t, std::shared_ptr<Session>> sessions_;

public:
    ClientRegistry() = default;

    std::shared_ptr<Session> add(std::shared_ptr<asio::ip::tcp::socket> socket)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        uint64_t id = next_id_++;
        auto session = std::make_shared<Session>(id, socket);
        sessions_[id] = session;
        return session;
    }

    void remove(uint64_t id)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sessions_.erase(id);
    }

    std::shared_ptr<Session> get(uint64_t id)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = sessions_.find(id);
        if (it != sessions_.end())
        {
            return it->second;
        }
        return nullptr;
    }

    bool isUsernameLoggedIn(const std::string &username)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto &[id, session] : sessions_)
        {
            if (session->isAuthenticated() && session->getUsername() == username)
            {
                return true;
            }
        }
        return false;
    }

    size_t size()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return sessions_.size();
    }

    void broadcast(uint64_t sender_id, const Message &msg)
    {
        std::vector<std::shared_ptr<Session>> targets;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto &[id, session] : sessions_)
            {
                if (id != sender_id && session->isAuthenticated())
                {
                    targets.push_back(session);
                }
            }
        }

        for (auto &session : targets)
        {
            session->send(msg);
        }
    }
};

