// test_validator.cpp - Module 1 in isolation (links only database + vote_validator).
#include "test_helpers.h"
#include "vote_validator.h"

int main() {
    TestRunner t;
    std::cout << "=== Vote validation tests ===\n";

    Database db(":memory:");
    loadSchemaAndSeed(db);
    VoteValidator validator(db);

    t.check(validator.validate(1, 1).status == ValidationStatus::Valid,
            "registered voter + active candidate -> Valid");
    t.check(validator.validate(999, 1).status == ValidationStatus::VoterNotFound,
            "unknown voter -> VoterNotFound");
    t.check(validator.validate(1, 999).status == ValidationStatus::CandidateNotFound,
            "unknown candidate -> CandidateNotFound");
    t.check(validator.validate(1, 4).status == ValidationStatus::CandidateInactive,
            "withdrawn candidate -> CandidateInactive");
    t.check(validator.validate(0, 1).status == ValidationStatus::InvalidInput,
            "voter ID 0 -> InvalidInput");
    t.check(validator.validate(1, -5).status == ValidationStatus::InvalidInput,
            "negative candidate ID -> InvalidInput");

    db.exec("UPDATE election SET status = 'CLOSED';");
    t.check(validator.validate(1, 1).status == ValidationStatus::ElectionNotOpen,
            "election CLOSED -> ElectionNotOpen");
    db.exec("UPDATE election SET status = 'NOT_STARTED';");
    t.check(validator.validate(1, 1).status == ValidationStatus::ElectionNotOpen,
            "election NOT_STARTED -> ElectionNotOpen");
    db.exec("UPDATE election SET status = 'OPEN';");
    t.check(validator.validate(2, 3).ok(),
            "election re-opened -> Valid again");

    return t.summary("Vote validation");
}
