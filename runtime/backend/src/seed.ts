import path from 'node:path';
import { openDatabase, projectRoot } from './database';
import dotenv from 'dotenv';
dotenv.config({ path: path.join(projectRoot, '.env') });
const db = openDatabase(process.env.DATABASE_PATH || path.join(projectRoot, 'runtime/backend/data/safeapi.db'));
console.log(JSON.stringify({ migration: 2, users: db.prepare('SELECT COUNT(*) AS count FROM demo_users').get(), documents: db.prepare('SELECT COUNT(*) AS count FROM documents').get() }));
db.close();
