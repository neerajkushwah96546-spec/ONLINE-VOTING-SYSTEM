// duplicate_checker.h - Module 2: one voter, one vote.
#pragma once
#include "database.h"
#include <string>
#include <string>

enum class RecordStatus {
    Recorded,       // ballot stored, voter flagged
    AlreadyVoted,   // duplicate attempt blocked
    Failed          // unknown voter, bad candidate, or database error (nothing was changed)
};

struct RecordResult {
    RecordStatus status;
    std::string message;
};

const char* toString(RecordStatus status);

class DuplicateChecker {
public:
    explicit DuplicateChecker(Database& db) : db_(db) {}

    // Read-only check of the has_voted flag (false for an unknown voter).
    bool hasVoted(int voterId);

    // Atomically: set has_voted = 1 (only if it was 0) AND store the ballot.
    RecordResult recordVote(int voterId, int candidateId, const std::string& receiptCode = "");

private:
    Database& db_;
};
