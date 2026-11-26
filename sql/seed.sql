-- Online Voting System sample data (SQLite)
-- Legacy SHA-256 demo hashes are automatically migrated to PBKDF2 after the
-- account's first successful sign-in. New accounts use PBKDF2 immediately.

INSERT INTO election (election_id, title, status, deadline)
VALUES (1, 'Student Council Election 2026', 'OPEN', '27 November 2026');

INSERT INTO admins (username, password_hash) VALUES
    ('admin', '713bfda78870bf9d1b261f565286f85e97ee614efe5f0faf7c34e7ca4f65baca');

INSERT INTO voters (full_name, email, password_hash) VALUES
    ('Aarav Mehta', 'aarav@mitsgwl.ac.in', '50f338f866ee2cc01c0002bb3dce50f93fae5ba45bf7a3b1967025a3d4cf9a72'),
    ('Diya Kapoor', 'diya@mitsgwl.ac.in', '49326dc0c12e39844868f84da4915d79e07c1f5ec9d6d2944cd064c5d79cc938'),
    ('Rohan Iyer', 'rohan@mitsgwl.ac.in', 'db52fb290f2ebb27bfdf74b9e924c7c8a4178e4aa444813a56aeefd7c930083c'),
    ('Sneha Reddy', 'sneha@mitsgwl.ac.in', 'c9106a38409bc16e0b80a3e5e87c3b120a8a0cfe968756911136948a79ea8ed9'),
    ('Vikram Joshi', 'vikram@mitsgwl.ac.in', '7eb17cb7c871973a65d7ec7ec0ce69421da63cd0a7c99dff0c4d9fff92986700');

INSERT INTO candidates (full_name, party, course, agenda, color, party_symbol, is_active) VALUES
    ('Addwita Shrivastava', 'Student Unity', 'Third-year Computer Science Engineering',
     'Focused on reliable campus Wi-Fi, extended library hours, and practical lab access.', '#0f766e', '★', 1),
    ('Siddhant Sahay', 'Campus Forward', 'Final-year Electrical Engineering',
     'Plans affordable canteen meals, stronger student clubs, and transparent event funding.', '#a33813', '▰', 1),
    ('Yash Kangude', 'Independent', 'Second-year Civil Engineering',
     'Working for mental-health support, safer transport, and more student feedback sessions.', '#6d28d9', '♟', 1),
    ('None of the above', '', '',
     'Choose this if you do not support any candidate.', '#475569', '', 1);
