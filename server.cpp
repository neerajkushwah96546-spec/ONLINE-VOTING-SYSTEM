// HTTP integration layer for the Online Voting System.
// Run from the project root: make server

#include "httplib.h"
#include "database.h"
#include "duplicate_checker.h"
#include "password_hasher.h"
#include "result_calculator.h"
#include "vote_validator.h"
#include "json.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <optional>
#include <random>
#include <regex>
#include <stdexcept>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

using json = nlohmann::json;

namespace {
const std::string DB_PATH = "voting.db";

struct Session {
    int accountId;
    std::string name;
    bool isAdmin = false;
    std::chrono::steady_clock::time_point expiresAt;
};
std::unordered_map<std::string, Session> sessions;
std::mutex sessionsMutex;
std::unordered_map<std::string, std::vector<std::chrono::steady_clock::time_point>> sensitiveRequests;
std::mutex sensitiveRequestsMutex;

std::string normalizeEmail(std::string email) {
    std::transform(email.begin(), email.end(), email.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return email;
}

bool isValidEmail(const std::string& email) {
    static const std::regex pattern(R"(^[^\s@]+@[^\s@]+\.[^\s@]+$)");
    return std::regex_match(email, pattern);
}

bool isCollegeEmail(const std::string& email) {
    constexpr const char* domain = "@mitsgwl.ac.in";
    const std::string suffix(domain);
    return email.size() > suffix.size() && email.compare(email.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string newToken() {
    std::random_device device;
    std::mt19937_64 engine(device());
    std::uniform_int_distribution<unsigned long long> distribution;
    std::string token;
    for (int i = 0; i < 4; ++i) {
        const auto value = distribution(engine);
        static constexpr char hex[] = "0123456789abcdef";
        for (int shift = 60; shift >= 0; shift -= 4) token += hex[(value >> shift) & 0xF];
    }
    return token;
}

std::string newReceiptCode() {
    static constexpr char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    std::random_device device;
    std::mt19937 engine(device());
    std::uniform_int_distribution<std::size_t> pick(0, sizeof(alphabet) - 2);
    std::string receipt;
    for (int i = 0; i < 8; ++i) {
        if (i == 4) receipt += '-';
        receipt += alphabet[pick(engine)];
    }
    return receipt;
}

std::optional<std::chrono::system_clock::time_point> parseElectionDeadline(const std::string& value) {
    const char* formats[] = {"%d %B %Y %I:%M %p", "%d %B %Y"};
    for (std::size_t index = 0; index < 2; ++index) {
        std::tm parsed{};
        std::istringstream input(value);
        input >> std::get_time(&parsed, formats[index]);
        if (input.fail()) continue;
        input >> std::ws;
        if (!input.eof()) continue;
        if (index == 1) {
            parsed.tm_hour = 23;
            parsed.tm_min = 59;
            parsed.tm_sec = 59;
        }
        parsed.tm_isdst = -1;
        const std::time_t localDeadline = std::mktime(&parsed);
        if (localDeadline == static_cast<std::time_t>(-1)) return std::nullopt;
        return std::chrono::system_clock::from_time_t(localDeadline);
    }
    return std::nullopt;
}

void closeElectionIfPastDeadline(Database& database) {
    std::string status;
    std::string deadlineText;
    {
        Statement election(database, "SELECT status, deadline FROM election WHERE election_id = 1;");
        if (!election.step()) return;
        status = election.columnText(0);
        deadlineText = election.columnText(1);
    }
    if (status != "OPEN") return;
    const auto deadline = parseElectionDeadline(deadlineText);
    if (!deadline || std::chrono::system_clock::now() < *deadline) return;
    database.exec("UPDATE election SET status = 'CLOSED', closed_by = 'System', "
        "closed_at = datetime('now','localtime') WHERE election_id = 1 AND status = 'OPEN';");
}

bool allowSensitiveRequest(const httplib::Request& request) {
    const auto now = std::chrono::steady_clock::now();
    const std::string key = request.remote_addr.empty() ? "unknown" : request.remote_addr;
    std::lock_guard<std::mutex> lock(sensitiveRequestsMutex);
    auto& requests = sensitiveRequests[key];
    const auto cutoff = now - std::chrono::minutes(1);
    requests.erase(std::remove_if(requests.begin(), requests.end(), [&](const auto& time) { return time < cutoff; }), requests.end());
    if (requests.size() >= 12) return false;
    requests.push_back(now);
    return true;
}

void sendJson(httplib::Response& response, int status, const json& body) {
    response.status = status;
    response.set_content(body.dump(), "application/json; charset=UTF-8");
}

std::optional<json> readJson(const httplib::Request& request, httplib::Response& response) {
    try { return json::parse(request.body); }
    catch (...) {
        sendJson(response, 400, {{"error", "Request body must contain valid JSON."}});
        return std::nullopt;
    }
}

std::optional<Session> requireSession(const httplib::Request& request, httplib::Response& response) {
    const auto header = request.get_header_value("Authorization");
    static const std::string prefix = "Bearer ";
    if (header.rfind(prefix, 0) != 0) {
        sendJson(response, 401, {{"error", "Sign in is required."}});
        return std::nullopt;
    }
    const auto token = header.substr(prefix.size());
    std::lock_guard<std::mutex> lock(sessionsMutex);
    const auto session = sessions.find(token);
    if (session == sessions.end() || session->second.expiresAt <= std::chrono::steady_clock::now()) {
        if (session != sessions.end()) sessions.erase(session);
        sendJson(response, 401, {{"error", "Your session has expired. Please sign in again."}});
        return std::nullopt;
    }
    return session->second;
}

std::optional<Session> requireAdmin(const httplib::Request& request, httplib::Response& response) {
    const auto session = requireSession(request, response);
    if (!session) return std::nullopt;
    if (!session->isAdmin) {
        sendJson(response, 403, {{"error", "Administrator access is required."}});
        return std::nullopt;
    }
    return session;
}

void addColumnIfMissing(Database& database, const std::string& table, const std::string& column, const std::string& definition) {
    Statement columns(database, "PRAGMA table_info(" + table + ");");
    while (columns.step()) if (columns.columnText(1) == column) return;
    database.exec("ALTER TABLE " + table + " ADD COLUMN " + definition + ";");
}

void initialiseDatabase() {
    Database database(DB_PATH);
    database.exec(Database::readFile("sql/schema.sql"));
    addColumnIfMissing(database, "election", "position_name", "position_name TEXT NOT NULL DEFAULT 'Student Council President'");
    addColumnIfMissing(database, "election", "deadline", "deadline TEXT NOT NULL DEFAULT '27 November 2026'");
    addColumnIfMissing(database, "election", "closed_by", "closed_by TEXT");
    addColumnIfMissing(database, "election", "closed_at", "closed_at TEXT");
    addColumnIfMissing(database, "election", "published_by", "published_by TEXT");
    addColumnIfMissing(database, "election", "published_at", "published_at TEXT");
    addColumnIfMissing(database, "election", "tie_break_candidate_id", "tie_break_candidate_id INTEGER");
    addColumnIfMissing(database, "election", "tie_break_method", "tie_break_method TEXT");
    addColumnIfMissing(database, "election", "tie_break_notes", "tie_break_notes TEXT");
    addColumnIfMissing(database, "election", "tie_break_by", "tie_break_by TEXT");
    addColumnIfMissing(database, "election", "tie_break_date", "tie_break_date TEXT");
    addColumnIfMissing(database, "voters", "vote_receipt", "vote_receipt TEXT");
    addColumnIfMissing(database, "voters", "voted_at", "voted_at TEXT");
    database.exec("CREATE UNIQUE INDEX IF NOT EXISTS idx_voters_vote_receipt ON voters(vote_receipt) WHERE vote_receipt IS NOT NULL;");
    addColumnIfMissing(database, "candidates", "course", "course TEXT NOT NULL DEFAULT ''");
    addColumnIfMissing(database, "candidates", "agenda", "agenda TEXT NOT NULL DEFAULT ''");
    addColumnIfMissing(database, "candidates", "color", "color TEXT NOT NULL DEFAULT '#2563eb'");
    addColumnIfMissing(database, "candidates", "party_symbol", "party_symbol TEXT NOT NULL DEFAULT '•'");

    // Keep databases created by earlier demo versions aligned with the
    // college-only account policy without touching user-created accounts.
    database.exec("UPDATE voters SET email = 'aarav@mitsgwl.ac.in' WHERE email = 'aarav@example.com';");
    database.exec("UPDATE voters SET email = 'diya@mitsgwl.ac.in' WHERE email = 'diya@example.com';");
    database.exec("UPDATE voters SET email = 'rohan@mitsgwl.ac.in' WHERE email = 'rohan@example.com';");
    database.exec("UPDATE voters SET email = 'sneha@mitsgwl.ac.in' WHERE email = 'sneha@example.com';");
    database.exec("UPDATE voters SET email = 'vikram@mitsgwl.ac.in' WHERE email = 'vikram@example.com';");

    Statement election(database, "SELECT COUNT(*) FROM election;");
    const bool empty = election.step() && election.columnInt(0) == 0;
    if (empty) database.exec(Database::readFile("sql/seed.sql"));
}

json electionDetails(Database& database) {
    Statement statement(database, "SELECT title, status, deadline, results_published, position_name, published_at, closed_at FROM election WHERE election_id = 1;");
    if (!statement.step()) throw std::runtime_error("Election details are unavailable.");
    return {{"title", statement.columnText(0)}, {"status", statement.columnText(1)},
            {"deadline", statement.columnText(2)}, {"resultsPublished", statement.columnInt(3) == 1},
            {"position", statement.columnText(4)}, {"publishedAt", statement.columnText(5)},
            {"closedAt", statement.columnText(6)}};
}

json makeVoterSession(const Session& session, const std::string& token) {
    return {{"token", token}, {"voter", {{"id", session.accountId}, {"name", session.name}}}};
}

Session makeSession(int accountId, const std::string& name, bool isAdmin = false) {
    return {accountId, name, isAdmin, std::chrono::steady_clock::now() + std::chrono::hours(2)};
}

}

int main() {
    try { initialiseDatabase(); }
    catch (const std::exception& error) {
        std::cerr << "Database startup failed: " << error.what() << "\n";
        return 1;
    }

    httplib::Server server;
    server.set_payload_max_length(64 * 1024);
    server.set_read_timeout(10);
    server.set_write_timeout(10);
    server.set_pre_routing_handler([](const httplib::Request&, httplib::Response& response) {
        response.set_header("X-Content-Type-Options", "nosniff");
        response.set_header("X-Frame-Options", "DENY");
        response.set_header("Referrer-Policy", "no-referrer");
        response.set_header("Content-Security-Policy",
            "default-src 'self'; style-src 'self' https://cdnjs.cloudflare.com; "
            "font-src https://cdnjs.cloudflare.com; script-src 'self' 'unsafe-inline'; "
            "connect-src 'self'; img-src 'self' data:; base-uri 'self'; frame-ancestors 'none'");
        return httplib::Server::HandlerResponse::Unhandled;
    });

    server.Get("/api/health", [](const httplib::Request&, httplib::Response& response) {
        sendJson(response, 200, {{"ok", true}, {"service", "online-voting-server"}});
    });

    server.Post("/api/login", [](const httplib::Request& request, httplib::Response& response) {
        if (!allowSensitiveRequest(request)) { sendJson(response, 429, {{"error", "Too many requests. Try again in a minute."}}); return; }
        const auto body = readJson(request, response);
        if (!body) return;
        const auto email = normalizeEmail(body->value("email", ""));
        const auto password = body->value("password", "");
        if (email.empty() || password.empty()) {
            sendJson(response, 400, {{"error", "Email and password are required."}});
            return;
        }
        try {
            Database database(DB_PATH);
            int voterId = 0;
            std::string voterName, storedHash;
            {
                Statement voter(database, "SELECT voter_id, full_name, password_hash FROM voters WHERE email = ?;");
                voter.bind(1, email);
                if (!voter.step()) { sendJson(response, 401, {{"error", "Invalid email or password."}}); return; }
                voterId = voter.columnInt(0);
                voterName = voter.columnText(1);
                storedHash = voter.columnText(2);
            }
            if (!PasswordHasher::verify(password, storedHash)) { sendJson(response, 401, {{"error", "Invalid email or password."}}); return; }
            if (PasswordHasher::needsUpgrade(storedHash)) {
                Statement upgrade(database, "UPDATE voters SET password_hash = ? WHERE voter_id = ?;");
                upgrade.bind(1, PasswordHasher::hash(password)).bind(2, voterId); upgrade.step();
            }
            const std::string token = newToken();
            const Session session = makeSession(voterId, voterName);
            { std::lock_guard<std::mutex> lock(sessionsMutex); sessions[token] = session; }
            sendJson(response, 200, makeVoterSession(session, token));
        } catch (const std::exception& error) {
            sendJson(response, 500, {{"error", error.what()}});
        }
    });

    server.Post("/api/register", [](const httplib::Request& request, httplib::Response& response) {
        if (!allowSensitiveRequest(request)) { sendJson(response, 429, {{"error", "Too many requests. Try again in a minute."}}); return; }
        const auto body = readJson(request, response);
        if (!body) return;
        const auto name = body->value("name", "");
        const auto email = normalizeEmail(body->value("email", ""));
        const auto password = body->value("password", "");
        if (name.empty() || name.size() > 80 || !isValidEmail(email) || !isCollegeEmail(email) || password.size() < 8 || password.size() > 128) {
            sendJson(response, 400, {{"error", "Use your MITS college email address and a password of at least 8 characters."}});
            return;
        }
        try {
            Database database(DB_PATH);
            Statement addVoter(database, "INSERT INTO voters (full_name, email, password_hash) VALUES (?, ?, ?);");
            addVoter.bind(1, name).bind(2, email).bind(3, PasswordHasher::hash(password));
            addVoter.step();
            const int voterId = static_cast<int>(sqlite3_last_insert_rowid(database.handle()));
            const Session session = makeSession(voterId, name);
            const std::string token = newToken();
            { std::lock_guard<std::mutex> lock(sessionsMutex); sessions[token] = session; }
            sendJson(response, 201, makeVoterSession(session, token));
        } catch (const std::exception&) {
            sendJson(response, 409, {{"error", "An account with that email already exists."}});
        }
    });

    server.Post("/api/admin/login", [](const httplib::Request& request, httplib::Response& response) {
        if (!allowSensitiveRequest(request)) { sendJson(response, 429, {{"error", "Too many requests. Try again in a minute."}}); return; }
        const auto body = readJson(request, response);
        if (!body) return;
        const auto username = body->value("username", "");
        const auto password = body->value("password", "");
        if (username.empty() || password.empty()) {
            sendJson(response, 400, {{"error", "Username and password are required."}});
            return;
        }
        try {
            Database database(DB_PATH);
            int adminId = 0;
            std::string adminName, storedHash;
            {
                Statement admin(database, "SELECT admin_id, username, password_hash FROM admins WHERE username = ?;");
                admin.bind(1, username);
                if (!admin.step()) { sendJson(response, 401, {{"error", "Invalid administrator credentials."}}); return; }
                adminId = admin.columnInt(0);
                adminName = admin.columnText(1);
                storedHash = admin.columnText(2);
            }
            if (!PasswordHasher::verify(password, storedHash)) { sendJson(response, 401, {{"error", "Invalid administrator credentials."}}); return; }
            if (PasswordHasher::needsUpgrade(storedHash)) {
                Statement upgrade(database, "UPDATE admins SET password_hash = ? WHERE admin_id = ?;");
                upgrade.bind(1, PasswordHasher::hash(password)).bind(2, adminId); upgrade.step();
            }
            const Session session = makeSession(adminId, adminName, true);
            const std::string token = newToken();
            { std::lock_guard<std::mutex> lock(sessionsMutex); sessions[token] = session; }
            sendJson(response, 200, {{"token", token}, {"admin", {{"name", session.name}}}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Post("/api/forgot-password", [](const httplib::Request& request, httplib::Response& response) {
        if (!allowSensitiveRequest(request)) { sendJson(response, 429, {{"error", "Too many requests. Try again in a minute."}}); return; }
        const auto body = readJson(request, response);
        if (!body) return;
        const auto email = normalizeEmail(body->value("email", ""));
        // The same response is returned for every valid email format so callers
        // cannot discover which email addresses are registered.
        if (!isValidEmail(email) || !isCollegeEmail(email)) { sendJson(response, 400, {{"error", "Enter your MITS college email address."}}); return; }
        try {
            Database database(DB_PATH);
            Statement voter(database, "SELECT voter_id FROM voters WHERE email = ?;");
            voter.bind(1, email);
            if (!voter.step()) { sendJson(response, 200, {{"message", "If an account exists, a reset link has been sent."}}); return; }

            const int voterId = voter.columnInt(0);
            const std::string rawToken = newToken();
            Statement invalidateOld(database, "DELETE FROM password_reset_tokens WHERE voter_id = ?;");
            invalidateOld.bind(1, voterId); invalidateOld.step();
            Statement token(database,
                "INSERT INTO password_reset_tokens (voter_id, token_hash, expires_at) "
                "VALUES (?, ?, datetime('now', 'localtime', '+30 minutes'));");
            token.bind(1, voterId).bind(2, PasswordHasher::tokenHash(rawToken));
            token.step();
            sendJson(response, 200, {{"message", "If that email is registered, a local reset link is ready."},
                {"developmentResetUrl", "http://127.0.0.1:8080/reset-password.html?token=" + rawToken}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Post("/api/reset-password", [](const httplib::Request& request, httplib::Response& response) {
        const auto body = readJson(request, response);
        if (!body) return;
        const auto token = body->value("token", "");
        const auto password = body->value("password", "");
        if (token.size() != 64 || password.size() < 8 || password.size() > 128) {
            sendJson(response, 400, {{"error", "Use a valid reset link and an 8-character password."}});
            return;
        }
        try {
            Database database(DB_PATH);
            database.exec("BEGIN IMMEDIATE;");
            Statement find(database,
                "SELECT reset_id, voter_id FROM password_reset_tokens "
                "WHERE token_hash = ? AND used_at IS NULL AND expires_at > datetime('now', 'localtime');");
            find.bind(1, PasswordHasher::tokenHash(token));
            if (!find.step()) { database.exec("ROLLBACK;"); sendJson(response, 400, {{"error", "This reset link is invalid or has expired."}}); return; }
            const int resetId = find.columnInt(0);
            const int voterId = find.columnInt(1);
            Statement updatePassword(database, "UPDATE voters SET password_hash = ? WHERE voter_id = ?;");
            updatePassword.bind(1, PasswordHasher::hash(password)).bind(2, voterId); updatePassword.step();
            Statement useToken(database, "UPDATE password_reset_tokens SET used_at = datetime('now') WHERE reset_id = ?;");
            useToken.bind(1, resetId); useToken.step();
            database.exec("COMMIT;");
            sendJson(response, 200, {{"message", "Password updated. You can now sign in."}});
        } catch (const std::exception& error) {
            // SQLite rolls an unfinished transaction back when this scoped
            // connection closes, so a failed reset cannot leave partial data.
            sendJson(response, 500, {{"error", error.what()}});
        }
    });

    server.Post("/api/logout", [](const httplib::Request& request, httplib::Response& response) {
        const auto header = request.get_header_value("Authorization");
        const std::string prefix = "Bearer ";
        if (header.rfind(prefix, 0) == 0) {
            std::lock_guard<std::mutex> lock(sessionsMutex);
            sessions.erase(header.substr(prefix.size()));
        }
        sendJson(response, 200, {{"success", true}});
    });

    server.Get("/api/election", [](const httplib::Request&, httplib::Response& response) {
        try { Database database(DB_PATH); closeElectionIfPastDeadline(database); sendJson(response, 200, electionDetails(database)); }
        catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Get("/api/admin/overview", [](const httplib::Request& request, httplib::Response& response) {
        if (!requireAdmin(request, response)) return;
        try {
            Database database(DB_PATH);
            closeElectionIfPastDeadline(database);
            const auto result = ResultCalculator(database).calculate();
            Statement audit(database,
                "SELECT closed_by, closed_at, published_by, published_at, tie_break_candidate_id, "
                "tie_break_method, tie_break_notes, tie_break_by, tie_break_date "
                "FROM election WHERE election_id = 1;");
            if (!audit.step()) throw std::runtime_error("Election audit details are unavailable.");
            json tallies = json::array();
            for (const auto& tally : result.tallies)
                tallies.push_back({{"candidateId", tally.candidateId}, {"name", tally.name},
                    {"party", tally.party}, {"votes", tally.votes}, {"percent", tally.percent}});
            json winners = result.winnerIds;
            json tieBreak = nullptr;
            if (audit.columnInt(4) != 0) {
                tieBreak = {{"candidateId", audit.columnInt(4)}, {"method", audit.columnText(5)},
                    {"notes", audit.columnText(6)}, {"by", audit.columnText(7)}, {"date", audit.columnText(8)}};
            }
            sendJson(response, 200, {{"election", electionDetails(database)},
                {"totalVotes", result.totalVotes}, {"registeredVoters", result.registeredVoters},
                {"votersWhoVoted", result.votersWhoVoted}, {"turnoutPercent", result.turnoutPercent},
                {"consistent", result.consistent}, {"winnerIds", winners}, {"tallies", tallies},
                {"audit", {{"closedBy", audit.columnText(0)}, {"closedAt", audit.columnText(1)},
                    {"publishedBy", audit.columnText(2)}, {"publishedAt", audit.columnText(3)},
                    {"tieBreak", tieBreak}}}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Post("/api/admin/resolve-tie", [](const httplib::Request& request, httplib::Response& response) {
        const auto admin = requireAdmin(request, response);
        if (!admin) return;
        const auto body = readJson(request, response);
        if (!body) return;
        if (!body->contains("candidateId") || !(*body)["candidateId"].is_number_integer()) {
            sendJson(response, 400, {{"error", "Choose one of the candidates tied for first place."}});
            return;
        }
        const int candidateId = (*body)["candidateId"].get<int>();
        const auto method = body->value("method", "");
        const auto notes = body->value("notes", "");
        const auto date = body->value("date", "");
        static const std::regex datePattern(R"(^\d{4}-\d{2}-\d{2}$)");
        if (method.empty() || method.size() > 100 || notes.size() > 240 || !std::regex_match(date, datePattern)) {
            sendJson(response, 400, {{"error", "Enter a tie-break method, a valid date, and notes of at most 240 characters."}});
            return;
        }
        try {
            Database database(DB_PATH);
            {
                Statement state(database, "SELECT status, tie_break_candidate_id FROM election WHERE election_id = 1;");
                if (!state.step() || state.columnText(0) != "CLOSED") {
                    sendJson(response, 409, {{"error", "Close voting before recording a tie-break."}});
                    return;
                }
                if (state.columnInt(1) != 0) {
                    sendJson(response, 409, {{"error", "A tie-break decision has already been recorded for this election."}});
                    return;
                }
            }
            const auto result = ResultCalculator(database).calculate();
            if (!result.consistent) {
                sendJson(response, 409, {{"error", "Resolve the ballot-count audit mismatch before recording a tie-break."}});
                return;
            }
            if (!result.isTie() || std::find(result.winnerIds.begin(), result.winnerIds.end(), candidateId) == result.winnerIds.end()) {
                sendJson(response, 400, {{"error", "The selected candidate is not tied for first place."}});
                return;
            }
            Statement record(database, "UPDATE election SET tie_break_candidate_id = ?, tie_break_method = ?, "
                "tie_break_notes = ?, tie_break_by = ?, tie_break_date = ? "
                "WHERE election_id = 1 AND status = 'CLOSED' AND tie_break_candidate_id IS NULL;");
            record.bind(1, candidateId).bind(2, method).bind(3, notes).bind(4, admin->name).bind(5, date).step();
            if (database.changes() != 1) {
                sendJson(response, 409, {{"error", "The tie-break decision could not be recorded."}});
                return;
            }
            sendJson(response, 200, {{"message", "Tie-break decision recorded."}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Get("/api/candidates", [](const httplib::Request&, httplib::Response& response) {
        try {
            Database database(DB_PATH);
            Statement statement(database, "SELECT candidate_id, full_name, party, course, agenda, color FROM candidates WHERE is_active = 1 ORDER BY candidate_id;");
            json candidates = json::array();
            while (statement.step()) {
                candidates.push_back({{"id", statement.columnInt(0)}, {"name", statement.columnText(1)},
                    {"party", statement.columnText(2)}, {"course", statement.columnText(3)},
                    {"agenda", statement.columnText(4)}, {"color", statement.columnText(5)},
                    {"partySymbol", "•"}, {"active", true}});
            }
            sendJson(response, 200, {{"candidates", candidates}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Get("/api/me", [](const httplib::Request& request, httplib::Response& response) {
        const auto session = requireSession(request, response);
        if (!session) return;
        try {
            Database database(DB_PATH);
            Statement voter(database, "SELECT has_voted, vote_receipt, voted_at FROM voters WHERE voter_id = ?;");
            voter.bind(1, session->accountId);
            if (!voter.step()) { sendJson(response, 401, {{"error", "Voter account no longer exists."}}); return; }
            sendJson(response, 200, {{"voter", {{"id", session->accountId}, {"name", session->name},
                {"hasVoted", voter.columnInt(0) == 1}, {"receipt", voter.columnText(1)}, {"votedAt", voter.columnText(2)}}}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Post("/api/vote", [](const httplib::Request& request, httplib::Response& response) {
        const auto session = requireSession(request, response);
        if (!session) return;
        const auto body = readJson(request, response);
        if (!body || !body->contains("candidateId") || !(*body)["candidateId"].is_number_integer()) {
            sendJson(response, 400, {{"error", "candidateId is required."}});
            return;
        }
        const int candidateId = (*body)["candidateId"].get<int>();
        try {
            Database database(DB_PATH);
            closeElectionIfPastDeadline(database);
            if (session->isAdmin) { sendJson(response, 403, {{"error", "Administrator accounts cannot cast votes."}}); return; }
            const auto validation = VoteValidator(database).validate(session->accountId, candidateId);
            if (!validation.ok()) { sendJson(response, 400, {{"error", validation.message}}); return; }
            const std::string receipt = newReceiptCode();
            const auto result = DuplicateChecker(database).recordVote(session->accountId, candidateId, receipt);
            if (result.status != RecordStatus::Recorded) { sendJson(response, 409, {{"error", result.message}}); return; }
            Statement recorded(database, "SELECT voted_at FROM voters WHERE voter_id = ?;");
            recorded.bind(1, session->accountId);
            const std::string votedAt = recorded.step() ? recorded.columnText(0) : "";
            sendJson(response, 201, {{"success", true}, {"message", result.message},
                {"receipt", receipt}, {"votedAt", votedAt}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Post("/api/admin/close-election", [](const httplib::Request& request, httplib::Response& response) {
        const auto admin = requireAdmin(request, response);
        if (!admin) return;
        try {
            Database database(DB_PATH);
            closeElectionIfPastDeadline(database);
            Statement close(database, "UPDATE election SET status = 'CLOSED', closed_by = ?, "
                "closed_at = datetime('now','localtime'), results_published = 0, published_by = NULL, published_at = NULL, "
                "tie_break_candidate_id = NULL, tie_break_method = NULL, tie_break_notes = NULL, tie_break_by = NULL, tie_break_date = NULL "
                "WHERE election_id = 1 AND status = 'OPEN';");
            close.bind(1, admin->name).step();
            if (database.changes() == 0) { sendJson(response, 409, {{"error", "Only an open election can be closed."}}); return; }
            sendJson(response, 200, {{"message", "Voting is closed. Review the count before publishing results."}, {"election", electionDetails(database)}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Post("/api/admin/reset-demo-election", [](const httplib::Request& request, httplib::Response& response) {
        if (!requireAdmin(request, response)) return;
        try {
            Database database(DB_PATH);
            database.exec("BEGIN IMMEDIATE;");
            // Ballots are normally immutable. This administrator-only demo reset
            // temporarily removes the delete guard inside the same transaction.
            database.exec("DROP TRIGGER IF EXISTS votes_no_delete;");
            database.exec("DELETE FROM votes;");
            database.exec("UPDATE voters SET has_voted = 0, vote_receipt = NULL, voted_at = NULL;");
            database.exec("UPDATE election SET status = 'OPEN', results_published = 0, "
                "closed_by = NULL, closed_at = NULL, published_by = NULL, published_at = NULL, "
                "tie_break_candidate_id = NULL, tie_break_method = NULL, tie_break_notes = NULL, tie_break_by = NULL, tie_break_date = NULL "
                "WHERE election_id = 1;");
            if (database.changes() != 1) throw std::runtime_error("The election row could not be reset.");
            database.exec("CREATE TRIGGER votes_no_delete BEFORE DELETE ON votes BEGIN SELECT RAISE(ABORT, 'votes cannot be deleted'); END;");
            database.exec("COMMIT;");
            sendJson(response, 200, {{"message", "Demo election reset. All ballots were cleared, accounts and candidates were kept, and voting is open again."},
                {"election", electionDetails(database)}});
        } catch (const std::exception& error) {
            try { Database rollbackDatabase(DB_PATH); rollbackDatabase.exec("ROLLBACK;"); } catch (...) {}
            sendJson(response, 500, {{"error", std::string("Demo election reset failed: ") + error.what()}});
        }
    });

    server.Post("/api/admin/publish-results", [](const httplib::Request& request, httplib::Response& response) {
        const auto admin = requireAdmin(request, response);
        if (!admin) return;
        try {
            Database database(DB_PATH);
            const auto result = ResultCalculator(database).calculate();
            if (!result.consistent) {
                sendJson(response, 409, {{"error", "Vote audit failed: " + std::to_string(result.totalVotes) +
                    " ballots are recorded, but " + std::to_string(result.votersWhoVoted) +
                    " voter accounts are marked as having voted. Results were not published."}});
                return;
            }
            Statement publish(database, "UPDATE election SET results_published = 1, published_by = ?, "
                "published_at = datetime('now','localtime') WHERE election_id = 1 AND status = 'CLOSED';");
            publish.bind(1, admin->name).step();
            if (database.changes() == 0) { sendJson(response, 409, {{"error", "Close the election before publishing results."}}); return; }
            sendJson(response, 200, {{"message", "Results are now published."}, {"election", electionDetails(database)}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    server.Get("/api/results", [](const httplib::Request&, httplib::Response& response) {
        try {
            Database database(DB_PATH);
            const auto election = electionDetails(database);
            if (!election["resultsPublished"].get<bool>()) {
                sendJson(response, 403, {{"error", "Results have not been published yet."}});
                return;
            }
            const auto result = ResultCalculator(database).calculate();
            json tallies = json::array();
            for (const auto& tally : result.tallies) {
                Statement candidate(database, "SELECT color FROM candidates WHERE candidate_id = ?;");
                candidate.bind(1, tally.candidateId);
                const bool present = candidate.step();
                tallies.push_back({{"candidateId", tally.candidateId}, {"name", tally.name}, {"party", tally.party},
                    {"votes", tally.votes}, {"percent", tally.percent},
                    {"color", present ? candidate.columnText(0) : "#2563eb"},
                    {"partySymbol", "•"}});
            }
            Statement tieRecord(database,
                "SELECT tie_break_candidate_id, tie_break_method, tie_break_notes, tie_break_by, tie_break_date "
                "FROM election WHERE election_id = 1;");
            if (!tieRecord.step()) throw std::runtime_error("Tie-break record is unavailable.");
            const int resolvedCandidateId = tieRecord.columnInt(0);
            const bool tieResolved = result.isTie() && resolvedCandidateId != 0 &&
                std::find(result.winnerIds.begin(), result.winnerIds.end(), resolvedCandidateId) != result.winnerIds.end();
            json finalWinnerIds = result.winnerIds;
            json tieBreak = nullptr;
            if (tieResolved) {
                finalWinnerIds = json::array({resolvedCandidateId});
                tieBreak = {{"candidateId", resolvedCandidateId}, {"method", tieRecord.columnText(1)},
                    {"notes", tieRecord.columnText(2)}, {"by", tieRecord.columnText(3)},
                    {"date", tieRecord.columnText(4)}};
            }
            const bool tiePending = result.isTie() && !tieResolved;
            const std::string outcome = tiePending ? "tie_pending" : tieResolved ? "tie_resolved" :
                result.winnerIds.empty() ? "no_votes" : "winner";
            json winnerMargin = nullptr;
            bool winnerHasMajority = false;
            if (!result.isTie() && result.winnerIds.size() == 1 && !result.tallies.empty()) {
                const int runnerUpVotes = result.tallies.size() > 1 ? result.tallies[1].votes : 0;
                winnerMargin = result.tallies[0].votes - runnerUpVotes;
                winnerHasMajority = result.totalVotes > 0 && result.tallies[0].votes * 2 > result.totalVotes;
            }
            sendJson(response, 200, {{"election", election}, {"totalVotes", result.totalVotes},
                {"registeredVoters", result.registeredVoters}, {"votersWhoVoted", result.votersWhoVoted},
                {"turnoutPercent", result.turnoutPercent}, {"winnerIds", finalWinnerIds},
                {"tiedCandidateIds", result.isTie() ? json(result.winnerIds) : json::array()},
                {"outcome", outcome}, {"winnerMargin", winnerMargin}, {"winnerHasMajority", winnerHasMajority},
                {"tieBreak", tieBreak}, {"consistent", result.consistent}, {"tallies", tallies}});
        } catch (const std::exception& error) { sendJson(response, 500, {{"error", error.what()}}); }
    });

    if (!server.set_mount_point("/", "web")) {
        std::cerr << "Could not mount the web folder. Run the server from the project root.\n";
        return 1;
    }
    std::cout << "Online Voting System server running at http://127.0.0.1:8080\n";
    return server.listen("127.0.0.1", 8080) ? 0 : 1;
}
