// database.h - thin RAII wrapper around the SQLite C API.
// Every module talks to the database only through these two classes.
#pragma once
#include <sqlite3.h>
#include <string>

class Database {
public:
    explicit Database(const std::string& path);   // use ":memory:" for a throw-away DB
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void exec(const std::string& sql);            // statements without parameters
    int  changes() const;                         // rows changed by the last INSERT/UPDATE/DELETE
    sqlite3* handle() const { return db_; }

    static std::string readFile(const std::string& path);

private:
    sqlite3* db_ = nullptr;
};

// A prepared statement. Values are always BOUND, never concatenated into the
// SQL text - this is the SQL-injection defence identified in Milestone 1.
class Statement {
public:
    Statement(Database& db, const std::string& sql);
    ~Statement();
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    Statement& bind(int index, int value);
    Statement& bind(int index, const std::string& value);
    bool step();                                  // true = a row is available, false = done
    int columnInt(int col) const;
    std::string columnText(int col) const;

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};
