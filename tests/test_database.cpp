// test_database.cpp - checks the SQL database set-up and its integrity rules.
#include "test_helpers.h"

int main() {
    TestRunner t;
    std::cout << "=== Database layer tests ===\n";

    Database db(":memory:");
    loadSchemaAndSeed(db);

    t.check(scalar(db, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' "
                       "AND name IN ('election','admins','voters','candidates','votes','password_reset_tokens');") == 6,
            "schema creates all 6 application tables");
    t.check(scalar(db, "SELECT COUNT(*) FROM voters;") == 5 &&
            scalar(db, "SELECT COUNT(*) FROM candidates;") == 4,
            "seed data loaded (5 voters, 4 candidates)");
    t.check(scalar(db, "SELECT COUNT(*) FROM voters WHERE has_voted = 0;") == 5,
            "every voter starts with has_voted = 0");

    t.check(isRejected(db, "UPDATE voters SET has_voted = 2 WHERE voter_id = 1;"),
            "CHECK rejects has_voted outside {0,1}");
    t.check(isRejected(db, "INSERT INTO voters (full_name,email,password_hash) "
                           "VALUES ('Clone','aarav@mitsgwl.ac.in','x');"),
            "UNIQUE rejects a duplicate voter email");
    t.check(isRejected(db, "INSERT INTO votes (candidate_id) VALUES (999);"),
            "FOREIGN KEY rejects a ballot for a non-existent candidate");
    t.check(isRejected(db, "UPDATE election SET status = 'PAUSED';"),
            "CHECK rejects an invalid election status");

    db.exec("INSERT INTO votes (candidate_id) VALUES (1);");
    t.check(isRejected(db, "UPDATE votes SET candidate_id = 2;"),
            "trigger blocks changing a cast ballot");
    t.check(isRejected(db, "DELETE FROM votes;"),
            "trigger blocks deleting a cast ballot");

    // SQL-injection check: the hostile text is BOUND as data, so it matches nothing
    // and the voters table is untouched.
    {
        Statement s(db, "SELECT COUNT(*) FROM voters WHERE email = ?;");
        s.bind(1, std::string("x' OR '1'='1"));
        s.step();
        t.check(s.columnInt(0) == 0, "injection string bound as a parameter matches 0 rows");
    }
    t.check(scalar(db, "SELECT COUNT(*) FROM voters;") == 5,
            "voters table intact after the injection attempt");

    return t.summary("Database layer");
}
