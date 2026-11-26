// result_calculator.h - Module 3: count the ballots and report the outcome.
#pragma once
#include "database.h"
#include <string>
#include <vector>

struct CandidateTally {
    int candidateId;
    std::string name;
    std::string party;
    int votes;
    double percent;          // share of all ballots cast
};

struct ElectionResult {
    std::vector<CandidateTally> tallies;   // highest votes first
    int totalVotes = 0;                    // ballots in the votes table
    int registeredVoters = 0;
    int votersWhoVoted = 0;                // voters flagged has_voted = 1
    double turnoutPercent = 0.0;
    std::vector<int> winnerIds;            // empty if no votes, 2+ entries on a tie
    bool consistent = true;                // ballots counted == voters flagged

    bool isTie() const { return winnerIds.size() > 1; }
};

class ResultCalculator {
public:
    explicit ResultCalculator(Database& db) : db_(db) {}
    ElectionResult calculate();

private:
    Database& db_;
};
