// test_duplicate.cpp - Module 2 in isolation (links only database + duplicate_checker).
#include "test_helpers.h"
#include "duplicate_checker.h"
#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>

int main() {
    TestRunner t;
    std::cout << "=== Duplicate checking tests ===\n";

    {
        Database db(":memory:");
        loadSchemaAndSeed(db);
        DuplicateChecker checker(db);

        t.check(!checker.hasVoted(1), "new voter: hasVoted = false");

        RecordResult first = checker.recordVote(1, 1);
        t.check(first.status == RecordStatus::Recorded, "first vote is recorded");
        t.check(checker.hasVoted(1), "after voting: hasVoted = true");
        t.check(scalar(db, "SELECT COUNT(*) FROM votes;") == 1, "exactly one ballot stored");

        RecordResult second = checker.recordVote(1, 2);
        t.check(second.status == RecordStatus::AlreadyVoted, "second attempt -> AlreadyVoted");
        t.check(scalar(db, "SELECT COUNT(*) FROM votes;") == 1 &&
                scalar(db, "SELECT COUNT(*) FROM votes WHERE candidate_id = 2;") == 0,
                "duplicate attempt stored nothing");

        t.check(checker.recordVote(999, 1).status == RecordStatus::Failed,
                "unknown voter -> Failed");

        RecordResult bad = checker.recordVote(2, 999);
        t.check(bad.status == RecordStatus::Failed, "invalid candidate -> Failed");
        t.check(!checker.hasVoted(2), "failed vote rolled back: voter 2 can still vote");
        t.check(checker.recordVote(2, 3).status == RecordStatus::Recorded,
                "voter 2 votes successfully afterwards");
    }

    // Concurrency: 8 separate connections race to record a vote for the SAME voter.
    {
        const char* path = "test_concurrency.db";
        std::remove(path);
        {
            Database setup(path);
            loadSchemaAndSeed(setup);
        }

        const int THREADS = 8;
        std::atomic<int> recorded{0}, blocked{0}, failed{0};
        std::atomic<bool> go{false};
        std::vector<std::thread> pool;

        for (int i = 0; i < THREADS; ++i) {
            pool.emplace_back([&]() {
                Database conn(path);
                DuplicateChecker checker(conn);
                while (!go) std::this_thread::yield();
                RecordResult r = checker.recordVote(3, 1);
                if (r.status == RecordStatus::Recorded)          ++recorded;
                else if (r.status == RecordStatus::AlreadyVoted) ++blocked;
                else                                             ++failed;
            });
        }
        go = true;
        for (auto& th : pool) th.join();

        std::cout << "  (concurrency run: " << recorded << " recorded, "
                  << blocked << " blocked, " << failed << " failed)\n";
        t.check(recorded == 1 && blocked == THREADS - 1 && failed == 0,
                "8 simultaneous attempts by one voter -> exactly 1 vote recorded");

        Database check(path);
        t.check(scalar(check, "SELECT COUNT(*) FROM votes;") == 1,
                "database holds exactly 1 ballot after the race");
        std::remove(path);
    }

    return t.summary("Duplicate checking");
}
