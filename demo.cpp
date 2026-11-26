// demo.cpp - the three modules working together (validate -> record -> tally).
#include "database.h"
#include "duplicate_checker.h"
#include "result_calculator.h"
#include "vote_validator.h"
#include <iomanip>
#include <iostream>

#ifndef SQL_DIR
#define SQL_DIR "sql"
#endif

struct Attempt { int voterId; int candidateId; const char* note; };

int main() {
    Database db(":memory:");
    db.exec(Database::readFile(std::string(SQL_DIR) + "/schema.sql"));
    db.exec(Database::readFile(std::string(SQL_DIR) + "/seed.sql"));

    VoteValidator validator(db);
    DuplicateChecker duplicates(db);
    ResultCalculator calculator(db);

    const Attempt attempts[] = {
        {1,   1, "normal vote"},
        {2,   1, "normal vote"},
        {1,   2, "same voter tries again"},
        {3,   4, "withdrawn candidate"},
        {4, 999, "candidate does not exist"},
        {999, 1, "voter is not registered"},
        {3,   3, "normal vote"},
        {4,   1, "normal vote"},
    };

    std::cout << "=== Online Voting System module demo ===\n\n";
    std::cout << std::left << std::setw(7) << "Voter" << std::setw(11) << "Candidate"
              << std::setw(27) << "Scenario" << "Outcome\n"
              << std::string(78, '-') << "\n";

    for (const auto& a : attempts) {
        std::string outcome;
        ValidationResult v = validator.validate(a.voterId, a.candidateId);      // Module 1
        if (!v.ok()) {
            outcome = std::string("REJECTED  (") + toString(v.status) + ")";
        } else {
            RecordResult r = duplicates.recordVote(a.voterId, a.candidateId);   // Module 2
            outcome = (r.status == RecordStatus::Recorded ? "ACCEPTED  " : "BLOCKED   ");
            outcome += std::string("(") + toString(r.status) + ")";
        }
        std::cout << std::left << std::setw(7) << a.voterId << std::setw(11) << a.candidateId
                  << std::setw(27) << a.note << outcome << "\n";
    }

    ElectionResult result = calculator.calculate();                              // Module 3
    std::cout << "\n--- Results ---\n";
    for (const auto& t : result.tallies)
        std::cout << std::left << std::setw(16) << t.name << std::setw(16) << t.party
                  << std::right << std::setw(3) << t.votes << " votes  "
                  << std::fixed << std::setprecision(1) << std::setw(5) << t.percent << "%\n";

    std::cout << "\nBallots counted : " << result.totalVotes
              << "\nTurnout         : " << result.votersWhoVoted << " of " << result.registeredVoters
              << " voters (" << std::setprecision(1) << result.turnoutPercent << "%)"
              << "\nAudit check     : " << (result.consistent ? "OK (ballots == voters flagged)" : "MISMATCH")
              << "\nWinner          : ";
    if (result.winnerIds.empty()) std::cout << "none yet\n";
    else for (const auto& t : result.tallies)
        if (t.votes == result.tallies.front().votes) std::cout << t.name << (result.isTie() ? " (tie) " : "\n");
    if (result.isTie()) std::cout << "\n";
    return 0;
}
