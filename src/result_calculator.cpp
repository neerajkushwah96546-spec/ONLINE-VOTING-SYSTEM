#include "result_calculator.h"

ElectionResult ResultCalculator::calculate() {
    ElectionResult result;

    // One query counts the ballots per candidate. LEFT JOIN keeps candidates
    // who received zero votes in the table.
    {
        Statement s(db_,
            "SELECT c.candidate_id, c.full_name, c.party, COUNT(v.vote_id) AS n "
            "FROM candidates c "
            "LEFT JOIN votes v ON v.candidate_id = c.candidate_id "
            "GROUP BY c.candidate_id "
            "ORDER BY n DESC, c.candidate_id ASC;");
        while (s.step()) {
            CandidateTally t{s.columnInt(0), s.columnText(1), s.columnText(2), s.columnInt(3), 0.0};
            result.totalVotes += t.votes;
            result.tallies.push_back(t);
        }
    }

    for (auto& t : result.tallies)
        if (result.totalVotes > 0)
            t.percent = 100.0 * t.votes / result.totalVotes;

    // Winner(s): everyone sharing the highest count (a tie yields 2+ entries).
    if (!result.tallies.empty() && result.tallies.front().votes > 0) {
        int top = result.tallies.front().votes;
        for (const auto& t : result.tallies)
            if (t.votes == top) result.winnerIds.push_back(t.candidateId);
    }

    // Turnout figures.
    {
        Statement s(db_, "SELECT COUNT(*), COALESCE(SUM(has_voted), 0) FROM voters;");
        if (s.step()) {
            result.registeredVoters = s.columnInt(0);
            result.votersWhoVoted   = s.columnInt(1);
        }
    }
    if (result.registeredVoters > 0)
        result.turnoutPercent = 100.0 * result.votersWhoVoted / result.registeredVoters;

    // Audit check: every flagged voter must correspond to exactly one ballot.
    result.consistent = (result.totalVotes == result.votersWhoVoted);

    return result;
}
