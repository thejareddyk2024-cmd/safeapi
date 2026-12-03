import { DatabaseSync } from 'node:sqlite';
import { mkdirSync, readFileSync } from 'node:fs';
import path from 'node:path';
import { scryptSync } from 'node:crypto';

export const projectRoot = path.resolve(__dirname, '../../..');
export function passwordHash(username: string, password: string) {
  return scryptSync(password, `safeapi-local-demo:${username}`, 32).toString('hex');
}
export function openDatabase(filename: string) {
  mkdirSync(path.dirname(filename), { recursive: true });
  const db = new DatabaseSync(filename);
  db.exec('PRAGMA foreign_keys=ON; PRAGMA journal_mode=WAL; PRAGMA busy_timeout=5000;');
  db.exec('BEGIN IMMEDIATE');
  try {
    db.exec(readFileSync(path.join(projectRoot, 'runtime/backend/db/migrations/002_runtime.sql'), 'utf8'));
    const needsSeed = Number(db.prepare('SELECT COUNT(*) AS count FROM demo_users').get()!.count) === 0;
    for (const role of ['guest', 'user', 'manager', 'admin']) db.prepare('INSERT OR IGNORE INTO demo_roles VALUES (?)').run(role);
    for (const [username, role] of [['guest', 'guest'], ['alice', 'user'], ['bob', 'user'], ['manager', 'manager'], ['admin', 'admin']]) {
      db.prepare('INSERT OR IGNORE INTO demo_users VALUES (?, ?, ?, ?)').run(username, username, role, passwordHash(username, `${username}-demo`));
    }
    if (needsSeed) for (const [id, owner, title] of [['alice-private', 'alice', 'Alice’s research notes'], ['bob-private', 'bob', 'Bob’s private roadmap'], ['manager-private', 'manager', 'Team planning']]) {
      db.prepare('INSERT OR IGNORE INTO documents VALUES (?, ?, ?, ?, ?)').run(id, owner, title, `Private content for ${owner}`, `Sensitive financial data for ${owner}`);
    }
    db.exec('COMMIT');
  } catch (error) { db.exec('ROLLBACK'); db.close(); throw error; }
  return db;
}
