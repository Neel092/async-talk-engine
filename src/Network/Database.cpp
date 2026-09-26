#include "Network/Database.hpp"
#include "Network/Logger.hpp"

#include <iostream>
#include <algorithm>

DatabaseManager::~DatabaseManager()
{
    close();
}

bool DatabaseManager::init(const std::string &dbPath)
{
    std::lock_guard<std::mutex> lock(mutex_);

    int rc = sqlite3_open(dbPath.c_str(), &db_);
    if (rc != SQLITE_OK)
    {
        LOG_ERROR("Failed to open SQLite database (" << dbPath << "): " << sqlite3_errmsg(db_));
        return false;
    }

    const char *createTableSql =
        "CREATE TABLE IF NOT EXISTS messages ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "sender TEXT NOT NULL, "
        "content TEXT NOT NULL, "
        "timestamp DATETIME DEFAULT CURRENT_TIMESTAMP"
        ");";

    char *errMsg = nullptr;
    rc = sqlite3_exec(db_, createTableSql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK)
    {
        LOG_ERROR("Failed to create messages table: " << (errMsg ? errMsg : "unknown error"));
        sqlite3_free(errMsg);
        return false;
    }

    LOG_INFO("SQLite database initialized successfully (" << dbPath << ").");
    return true;
}

void DatabaseManager::saveMessage(const std::string &sender, const std::string &content)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!db_)
    {
        return;
    }

    const char *insertSql = "INSERT INTO messages (sender, content) VALUES (?, ?);";
    sqlite3_stmt *stmt = nullptr;

    if (sqlite3_prepare_v2(db_, insertSql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        sqlite3_bind_text(stmt, 1, sender.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, content.c_str(), -1, SQLITE_TRANSIENT);

        if (sqlite3_step(stmt) != SQLITE_DONE)
        {
            LOG_ERROR("Failed to insert message into SQLite database: " << sqlite3_errmsg(db_));
        }
        sqlite3_finalize(stmt);
    }
    else
    {
        LOG_ERROR("Failed to prepare insert SQL statement: " << sqlite3_errmsg(db_));
    }
}

std::vector<ChatRecord> DatabaseManager::getLastMessages(int limit)
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ChatRecord> records;
    if (!db_)
    {
        return records;
    }

    const char *querySql = "SELECT id, sender, content, timestamp FROM messages ORDER BY id DESC LIMIT ?;";
    sqlite3_stmt *stmt = nullptr;

    if (sqlite3_prepare_v2(db_, querySql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        sqlite3_bind_int(stmt, 1, limit);

        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            ChatRecord record;
            record.id = sqlite3_column_int(stmt, 0);

            const unsigned char *senderText = sqlite3_column_text(stmt, 1);
            const unsigned char *contentText = sqlite3_column_text(stmt, 2);
            const unsigned char *timestampText = sqlite3_column_text(stmt, 3);

            record.sender = senderText ? reinterpret_cast<const char *>(senderText) : "";
            record.content = contentText ? reinterpret_cast<const char *>(contentText) : "";
            record.timestamp = timestampText ? reinterpret_cast<const char *>(timestampText) : "";

            records.push_back(record);
        }
        sqlite3_finalize(stmt);
    }
    else
    {
        LOG_ERROR("Failed to prepare select SQL statement: " << sqlite3_errmsg(db_));
    }

    // Reverse to chronological order (oldest first)
    std::reverse(records.begin(), records.end());
    return records;
}

void DatabaseManager::close()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_)
    {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}
