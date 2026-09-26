#pragma once

#include <string>
#include <vector>
#include <mutex>
#include <memory>
#include "sqlite3.h"

struct ChatRecord
{
    int id;
    std::string sender;
    std::string content;
    std::string timestamp;
};

class DatabaseManager
{
private:
    sqlite3 *db_{nullptr};
    std::mutex mutex_;

public:
    DatabaseManager() = default;
    ~DatabaseManager();

    bool init(const std::string &dbPath = "chat_history.db");
    void saveMessage(const std::string &sender, const std::string &content);
    std::vector<ChatRecord> getLastMessages(int limit = 20);
    void close();
};
