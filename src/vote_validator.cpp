#include "vote_validator.h"

const char* toString(ValidationStatus status) {
    switch (status) {
        case ValidationStatus::Valid:             return "Valid";
        case ValidationStatus::InvalidInput:      return "InvalidInput";
        case ValidationStatus::ElectionNotOpen:   return "ElectionNotOpen";
        case ValidationStatus::VoterNotFound:     return "VoterNotFound";
        case ValidationStatus::CandidateNotFound: return "CandidateNotFound";
        case ValidationStatus::CandidateInactive: return "CandidateInactive";
    }
    return "Unknown";
}

ValidationResult VoteValidator::validate(int voterId, int candidateId) {
    // Rule 1: IDs must be positive numbers.
    if (voterId <= 0 || candidateId <= 0)
        return {ValidationStatus::InvalidInput, "Voter ID and candidate ID must be positive numbers."};

    // Rule 2: the election must be open.
    {
        Statement s(db_, "SELECT status FROM election WHERE election_id = 1;");
        if (!s.step() || s.columnText(0) != "OPEN")
            return {ValidationStatus::ElectionNotOpen, "The election is not open for voting."};
    }

    // Rule 3: the voter must be registered.
    {
        Statement s(db_, "SELECT 1 FROM voters WHERE voter_id = ?;");
        s.bind(1, voterId);
        if (!s.step())
            return {ValidationStatus::VoterNotFound, "Voter is not registered."};
    }

    // Rule 4: the candidate must exist and still be contesting.
    {
        Statement s(db_, "SELECT is_active FROM candidates WHERE candidate_id = ?;");
        s.bind(1, candidateId);
        if (!s.step())
            return {ValidationStatus::CandidateNotFound, "Candidate does not exist."};
        if (s.columnInt(0) != 1)
            return {ValidationStatus::CandidateInactive, "Candidate is no longer contesting."};
    }

    return {ValidationStatus::Valid, "Vote request is valid."};
}
