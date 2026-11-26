// vote_validator.h - Module 1: is this vote request acceptable?
#pragma once
#include "database.h"
#include <string>

enum class ValidationStatus {
    Valid,
    InvalidInput,
    ElectionNotOpen,
    VoterNotFound,
    CandidateNotFound,
    CandidateInactive
};

struct ValidationResult {
    ValidationStatus status;
    std::string message;
    bool ok() const { return status == ValidationStatus::Valid; }
};

const char* toString(ValidationStatus status);

class VoteValidator {
public:
    explicit VoteValidator(Database& db) : db_(db) {}
    ValidationResult validate(int voterId, int candidateId);

private:
    Database& db_;
};
