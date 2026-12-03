-- Migration 001: Initial schema
-- Applied: 2026-10-11

CREATE TABLE IF NOT EXISTS policies (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    path TEXT NOT NULL,
    method TEXT NOT NULL,
    role TEXT NOT NULL,
    action TEXT NOT NULL CHECK(action IN ('ALLOW', 'DENY')),
    require_auth BOOLEAN NOT NULL DEFAULT 1,
    created_at TEXT DEFAULT CURRENT_TIMESTAMP,
    updated_at TEXT DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_policies_path_method ON policies(path, method);
CREATE INDEX IF NOT EXISTS idx_policies_role ON policies(role);
