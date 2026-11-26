-- Online Voting System database schema (SQLite)
-- Foreign keys are enforced per connection (the C++ Database class also turns them on).
PRAGMA foreign_keys = ON;

-- Single-row table that controls the state of the election.
CREATE TABLE IF NOT EXISTS election (
    election_id       INTEGER PRIMARY KEY CHECK (election_id = 1),
    title             TEXT    NOT NULL,
    position_name     TEXT    NOT NULL DEFAULT 'Student Council President',
    status            TEXT    NOT NULL DEFAULT 'NOT_STARTED'
                      CHECK (status IN ('NOT_STARTED', 'OPEN', 'CLOSED')),
    deadline          TEXT    NOT NULL,
    results_published INTEGER NOT NULL DEFAULT 0
                      CHECK (results_published IN (0, 1)),
    closed_by         TEXT,
    closed_at         TEXT,
    published_by      TEXT,
    published_at      TEXT,
    tie_break_candidate_id INTEGER REFERENCES candidates(candidate_id),
    tie_break_method  TEXT,
    tie_break_notes   TEXT,
    tie_break_by      TEXT,
    tie_break_date    TEXT
);

CREATE TABLE IF NOT EXISTS admins (
    admin_id      INTEGER PRIMARY KEY AUTOINCREMENT,
    username      TEXT NOT NULL UNIQUE,
    password_hash TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS voters (
    voter_id      INTEGER PRIMARY KEY AUTOINCREMENT,
    full_name     TEXT    NOT NULL,
    email         TEXT    NOT NULL UNIQUE,
    password_hash TEXT    NOT NULL,
    has_voted     INTEGER NOT NULL DEFAULT 0 CHECK (has_voted IN (0, 1)),
    vote_receipt  TEXT,
    voted_at      TEXT
);

-- A reset token is stored as a hash, never as the link token itself.
-- Tokens are single-use and expire; the voter can request a new one at any time.
CREATE TABLE IF NOT EXISTS password_reset_tokens (
    reset_id     INTEGER PRIMARY KEY AUTOINCREMENT,
    voter_id     INTEGER NOT NULL REFERENCES voters(voter_id) ON DELETE CASCADE,
    token_hash   TEXT    NOT NULL UNIQUE,
    expires_at   TEXT    NOT NULL,
    used_at      TEXT,
    created_at   TEXT    NOT NULL DEFAULT (datetime('now'))
);

CREATE INDEX IF NOT EXISTS idx_reset_token_expiry
ON password_reset_tokens (expires_at);

CREATE TABLE IF NOT EXISTS candidates (
    candidate_id INTEGER PRIMARY KEY AUTOINCREMENT,
    full_name    TEXT    NOT NULL,
    party        TEXT    NOT NULL DEFAULT 'Independent',
    course       TEXT    NOT NULL DEFAULT '',
    agenda       TEXT    NOT NULL DEFAULT '',
    color        TEXT    NOT NULL DEFAULT '#2563eb',
    party_symbol TEXT    NOT NULL DEFAULT '•',
    is_active    INTEGER NOT NULL DEFAULT 1 CHECK (is_active IN (0, 1))
);

-- Ballots are anonymous: there is deliberately NO voter_id column here.
-- voters.has_voted records THAT someone voted, votes records WHAT was chosen.
CREATE TABLE IF NOT EXISTS votes (
    vote_id      INTEGER PRIMARY KEY AUTOINCREMENT,
    candidate_id INTEGER NOT NULL REFERENCES candidates(candidate_id),
    cast_at      TEXT    NOT NULL DEFAULT (datetime('now'))
);

CREATE INDEX IF NOT EXISTS idx_votes_candidate ON votes(candidate_id);

-- Ballots are immutable once cast.
CREATE TRIGGER IF NOT EXISTS votes_no_update
BEFORE UPDATE ON votes
BEGIN
    SELECT RAISE(ABORT, 'votes cannot be modified');
END;

CREATE TRIGGER IF NOT EXISTS votes_no_delete
BEFORE DELETE ON votes
BEGIN
    SELECT RAISE(ABORT, 'votes cannot be deleted');
END;
