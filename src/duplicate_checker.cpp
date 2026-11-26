#include "duplicate_checker.h"
#include <exception>

const char* toString(RecordStatus status) {
    switch (status) {
        case RecordStatus::Recorded:     return "Recorded";
        case RecordStatus::AlreadyVoted: return "AlreadyVoted";
        case RecordStatus::Failed:       return "Failed";
    }
    return "Unknown";
}

bool DuplicateChecker::hasVoted(int voterId) {
    Statement s(db_, "SELECT has_voted FROM voters WHERE voter_id = ?;");
    s.bind(1, voterId);
    return s.step() && s.columnInt(0) == 1;
}

RecordResult DuplicateChecker::recordVote(int voterId, int candidateId, const std::string& receiptCode) {
    try {
        // IMMEDIATE takes the write lock now, so two simultaneous requests
        // for the same voter are forced to run one after the other.
        db_.exec("BEGIN IMMEDIATE;");

        // Step 1: flip the flag only if it is still 0. The WHERE clause makes
        // "check" and "set" one indivisible operation.
        {
            Statement mark(db_, "UPDATE voters SET has_voted = 1, vote_receipt = NULLIF(?, ''), "
                                "voted_at = datetime('now','localtime') "
                                "WHERE voter_id = ? AND has_voted = 0;");
            mark.bind(1, receiptCode).bind(2, voterId);
            mark.step();
        }

        if (db_.changes() != 1) {
            // Nothing changed: either the voter does not exist or has already voted.
            bool known = false;
            {
                Statement s(db_, "SELECT 1 FROM voters WHERE voter_id = ?;");
                s.bind(1, voterId);
                known = s.step();
            }
            db_.exec("ROLLBACK;");
            if (!known)
                return {RecordStatus::Failed, "Voter is not registered."};
            return {RecordStatus::AlreadyVoted, "Duplicate vote blocked: this voter has already voted."};
        }

        // Step 2: store the anonymous ballot. A bad candidate_id violates the
        // foreign key, throws, and the flag change above is rolled back too.
        {
            Statement ballot(db_, "INSERT INTO votes (candidate_id) VALUES (?);");
            ballot.bind(1, candidateId);
            ballot.step();
        }

        db_.exec("COMMIT;");
        return {RecordStatus::Recorded, "Vote recorded."};
    } catch (const std::exception& e) {
        try { db_.exec("ROLLBACK;"); } catch (...) {}
        return {RecordStatus::Failed, e.what()};
    }
}
