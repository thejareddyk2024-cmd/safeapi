const { spawn } = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const assert = require('node:assert/strict');
(async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-smoke-'));
  const child = spawn(process.execPath, ['runtime/backend/dist/server.js'], { cwd: path.resolve(__dirname, '..'), env: { ...process.env, PORT: '0', DATABASE_PATH: path.join(temporary, 'smoke.db'), BUILDS_PATH: path.join(temporary, 'builds') }, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
  const closed = new Promise(resolve => child.once('close', resolve));
  let stderr = '';
  child.stderr.on('data', chunk => { stderr += chunk; });
  try {
    const base = await new Promise((resolve, reject) => {
      let output = '';
      const timer = setTimeout(() => reject(new Error('Startup timed out: ' + stderr)), 30000);
      child.once('error', error => { clearTimeout(timer); reject(error); });
      child.once('exit', code => { clearTimeout(timer); reject(new Error(`Server exited ${code}: ${stderr}`)); });
      child.stdout.on('data', chunk => { output += chunk; const url = output.match(/http:\/\/127\.0\.0\.1:\d+/); if (url) { clearTimeout(timer); resolve(url[0]); } });
    });
    const health = await fetch(base + '/api/health'); assert.equal(health.status, 200); assert.equal((await health.json()).database, 'ready');
    const login = await fetch(base + '/api/auth/login', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ username: 'alice', password: 'alice-demo' }) });
    assert.equal(login.status, 200);
    const token = (await login.json()).token;
    const own = await fetch(base + '/api/documents/alice-private', { headers: { Authorization: `Bearer ${token}` } });
    const other = await fetch(base + '/api/documents/bob-private', { headers: { Authorization: `Bearer ${token}` } });
    assert.equal(own.status, 200); assert.equal(other.status, 403);
    await own.text(); await other.text();
    console.log('Actual server entry point: health 200, SQLite ready, login 200, own document 200, other owner 403.');
  } finally { child.kill(); await closed; fs.rmSync(temporary, { recursive: true, force: true }); }
})().catch(error => { console.error(error); process.exitCode = 1; });
