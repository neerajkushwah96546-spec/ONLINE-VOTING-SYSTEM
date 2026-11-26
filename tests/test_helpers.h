// test_helpers.h - tiny PASS/FAIL harness shared by the test programs.
#pragma once
#include "database.h"
#include <iostream>
#include <string>

#ifndef SQL_DIR
#define SQL_DIR "sql"
#endif

struct TestRunner {
    int passed = 0;
    int failed = 0;

    void check(bool condition, const std::string& name) {
        if (condition) { ++passed; std::cout << "  [PASS] " << name << "\n"; }
        else           { ++failed; std::cout << "  [FAIL] " << name << "\n"; }
    }

    // Returns the process exit code (0 = all tests passed).
    int summary(const std::string& suite) const {
        std::cout << "\n" << suite << ": " << passed << " passed, " << failed << " failed\n";
        return failed == 0 ? 0 : 1;
    }
};

// Builds a fresh database: schema first, then the sample data.
inline void loadSchemaAndSeed(Database& db) {
    db.exec(Database::readFile(std::string(SQL_DIR) + "/schema.sql"));
    db.exec(Database::readFile(std::string(SQL_DIR) + "/seed.sql"));
}

// Runs a single-value query such as "SELECT COUNT(*) FROM votes;".
inline int scalar(Database& db, const std::string& sql) {
    Statement s(db, sql);
    return s.step() ? s.columnInt(0) : -1;
}

// True if running the SQL throws (i.e. the database rejected it).
inline bool isRejected(Database& db, const std::string& sql) {
    try { db.exec(sql); return false; }
    catch (const std::exception&) { return true; }
}
