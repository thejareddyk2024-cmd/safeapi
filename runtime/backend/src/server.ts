import dotenv from 'dotenv';
import path from 'node:path';
import { createRuntime } from './app';
import { projectRoot } from './database';
dotenv.config({ path: path.join(projectRoot, '.env') });

async function main() {
  const runtime = await createRuntime({
    database: process.env.DATABASE_PATH || path.join(projectRoot, 'runtime/backend/data/safeapi.db'),
    builds: process.env.BUILDS_PATH || path.join(projectRoot, 'runtime/backend/data/builds'),
    compiler: process.env.SAFEAPI_COMPILER
  });
  const server = runtime.app.listen(Number(process.env.PORT || 3000), '127.0.0.1', () => console.log(`SafeAPI listening at http://127.0.0.1:${(server.address() as any).port}`));
  for (const signal of ['SIGTERM', 'SIGINT'] as const) process.on(signal, () => server.close(() => { runtime.close(); process.exit(0); }));
}
main().catch(error => { console.error(`Startup failed: ${error.message}`); process.exitCode = 1; });
