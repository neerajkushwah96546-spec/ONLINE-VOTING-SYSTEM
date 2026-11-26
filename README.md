# Online Voting System

A local, full-stack C++17 + SQLite student-election application. It is a working project demo, not a production election platform.

## Start the application

### Windows

1. Install a GCC/MinGW-w64 C++17 toolchain and `mingw32-make`.
2. Open a terminal in the project folder and run:

   ```powershell
   mingw32-make all
   ```

3. Double-click `run-server.cmd` from File Explorer and keep its window open.
4. Open [http://127.0.0.1:8080/login.html](http://127.0.0.1:8080/login.html) in your browser.

The server listens on `127.0.0.1`, so it is available only on the computer running it. Do **not** open the HTML files directly or through Live Server: the pages call the C++ API on port 8080.

Do **not** open the HTML files directly or through Live Server: the web pages call the C++ API on port 8080.

Demo voter: `aarav@mitsgwl.ac.in` / `voter1pass`  
Demo administrator: `admin` / `adminpass`

The first server start creates `voting.db` beside this README, preloaded from `sql/schema.sql` and `sql/seed.sql`. The database is intentionally ignored by Git; each clone creates its own local copy. Delete your local `voting.db` only when you deliberately want a fresh demo database.

## Normal workflow

1. A voter signs up or logs in.
2. The dashboard loads the election and candidates from SQLite through `/api`.
3. The voter selects a candidate, reviews the final confirmation, and submits one anonymous ballot.
4. An administrator signs in at [http://127.0.0.1:8080/admin.html](http://127.0.0.1:8080/admin.html), closes voting, and publishes the verified count.
5. Anyone can view the public result at [http://127.0.0.1:8080/results.html](http://127.0.0.1:8080/results.html).

## Password reset in local development

The **Forgot password** page creates a single-use reset token that expires in 30 minutes and displays a local reset link. This keeps the prototype self-contained for demonstration.

## Project layout

- `web/` — browser pages and shared CSS/JavaScript
- `server.cpp` — HTTP API and static-file server
- `src/` — database wrapper, validation, duplicate-vote transaction, result calculator, and password hashing
- `sql/` — SQLite schema and sample data
- `tests/` — C++ module tests
- `third_party/` — vendored SQLite, cpp-httplib, JSON, and SHA-256 header dependencies
- `build/` — generated server and test programs (created by the build; not committed)

## API routes

| Route | Purpose |
| --- | --- |
| `POST /api/register`, `POST /api/login`, `POST /api/logout` | voter authentication |
| `POST /api/forgot-password`, `POST /api/reset-password` | reset flow |
| `GET /api/election`, `GET /api/candidates`, `GET /api/me` | dashboard data |
| `POST /api/vote` | authenticated one-time vote |
| `POST /api/admin/login` | administrator authentication |
| `POST /api/admin/close-election` | ends voting |
| `POST /api/admin/reset-demo-election` | clears all demo ballots, resets voter flags, and reopens voting; keeps accounts and candidates |
| `POST /api/admin/resolve-tie` | records the administrator-entered tie-break outcome, method, and date |
| `POST /api/admin/publish-results` | performs audit check and makes totals public |
| `GET /api/admin/overview` | authenticated admin status, ballot audit, candidate tally, and activity record |
| `GET /api/results` | anonymous aggregate results after publication |

## Integrity and security measures

- Passwords created or reset now use **PBKDF2-HMAC-SHA256** with a random salt and 100,000 iterations. Original sample-account hashes migrate after successful login.
- All user values are passed to SQLite as bound parameters, not concatenated into SQL.
- The database transaction for a vote locks the voter record and only inserts one anonymous ballot.
- Ballots cannot be edited, and ordinary deletes are blocked by database triggers. The admin-only demo reset removes all demo ballots atomically and restores the delete trigger before it completes.
- Public results are unavailable until an administrator closes the election and publishes a consistent count.
- Reset tokens are hashed in the database, expire after 30 minutes, and work once.
- Browser responses include basic security headers; sessions are short-lived, random bearer tokens kept only in the browser session.

## Build and tests

With GCC/MinGW-w64 and `mingw32-make` installed, build the server and test programs with:

```powershell
mingw32-make all
mingw32-make test
```

Then start the server with `run-server.cmd`. The terminal build output is generated locally; the compiler/toolchain and `build/` directory are not included in this repository.

The existing test suite verifies schema constraints, SQL injection parameter binding, voting validation, an eight-attempt concurrent duplicate-vote race, results/tie logic, and vote-count consistency.

## Before public deployment

This project is deliberately limited to local/staging use. Before a real public election, use HTTPS behind a reverse proxy, a production database, verified student eligibility, secure session cookies, rate limiting, independent security review, backups, audit logs, and deployment secrets outside source control.
