const { createRuntime } = require('../dist/app');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
(async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-browser-'));
  const runtime = await createRuntime({ database: path.join(temporary, 'test.db'), builds: path.join(temporary, 'builds') });
  const server = runtime.app.listen(31990, '127.0.0.1', () => console.log('Browser-test API ready on 31990'));
  for (const signal of ['SIGINT', 'SIGTERM']) process.on(signal, () => server.close(() => { runtime.close(); fs.rmSync(temporary, { recursive: true, force: true }); process.exit(0); }));
})().catch(error => { console.error(error); process.exit(1); });
