// test_results.cpp - Module 3 in isolation (links only database + result_calculator).
// Test data is inserted with plain SQL so this module does not depend on the others.
#include "test_helpers.h"
#include "result_calculator.h"
#include <cmath>

static bool near(double a, double b) { return std::fabs(a - b) < 0.01; }

int main() {
    TestRunner t;
    std::cout << "=== Result calculation tests ===\n";

    // Scenario 1: no votes yet.
    {
        Database db(":memory:");
        loadSchemaAndSeed(db);
        ElectionResult r = ResultCalculator(db).calculate();
        t.check(r.totalVotes == 0 && r.winnerIds.empty(), "no votes -> total 0 and no winner");
        t.check(r.tallies.size() == 4 && near(r.tallies[0].percent, 0.0),
                "all candidates listed with 0 votes / 0%");
        t.check(r.consistent, "empty election is consistent");
    }

    // Scenario 2: clear winner. Candidate 1 gets 3 votes, 2 and 3 get one each.
    {
        Database db(":memory:");
        loadSchemaAndSeed(db);
        db.exec("INSERT INTO votes (candidate_id) VALUES (1),(1),(1),(2),(3);"
                "UPDATE voters SET has_voted = 1;");
        ElectionResult r = ResultCalculator(db).calculate();
        t.check(r.totalVotes == 5, "5 ballots counted");
        t.check(r.tallies[0].candidateId == 1 && r.tallies[0].votes == 3, "leader has 3 votes");
        t.check(near(r.tallies[0].percent, 60.0) && near(r.tallies[1].percent, 20.0),
                "percentages are 60% / 20% / 20%");
        t.check(r.winnerIds.size() == 1 && r.winnerIds[0] == 1 && !r.isTie(),
                "winner is candidate 1, no tie");
        t.check(near(r.turnoutPercent, 100.0) && r.registeredVoters == 5,
                "turnout is 100% (5 of 5 voters)");
        t.check(r.consistent, "ballots counted match voters flagged");
    }

    // Scenario 3: tie. Candidates 1 and 2 get two votes each.
    {
        Database db(":memory:");
        loadSchemaAndSeed(db);
        db.exec("INSERT INTO votes (candidate_id) VALUES (1),(1),(2),(2);"
                "UPDATE voters SET has_voted = 1 WHERE voter_id <= 4;");
        ElectionResult r = ResultCalculator(db).calculate();
        t.check(r.isTie() && r.winnerIds.size() == 2, "tie detected between two candidates");
        t.check(near(r.turnoutPercent, 80.0), "turnout is 80% (4 of 5 voters)");
        t.check(r.tallies.back().votes == 0, "candidates with no votes still appear");
    }

    // Scenario 4: audit check. A ballot exists but no voter is flagged.
    {
        Database db(":memory:");
        loadSchemaAndSeed(db);
        db.exec("INSERT INTO votes (candidate_id) VALUES (1);");
        ElectionResult r = ResultCalculator(db).calculate();
        t.check(!r.consistent, "audit flags 1 ballot but 0 voters flagged");
    }

    return t.summary("Result calculation");
}
