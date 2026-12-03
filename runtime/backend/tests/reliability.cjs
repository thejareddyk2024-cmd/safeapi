const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), os = require('node:os'), path = require('node:path');
const { createRuntime } = require('../dist/app');
test('compiler/artifact/database failure modes fail closed without host detail leaks', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-reliability-'));
  const options = { database: path.join(dir, 'db'), builds: path.join(dir, 'builds') };
  const runtime = await createRuntime(options);
  const server = runtime.app.listen(0, '127.0.0.1');
  await new Promise(resolve => server.once('listening', resolve));
  const base = `http://127.0.0.1:${server.address().port}`;
  let dbClosed = false;
  try {
    const login = await fetch(base + '/api/auth/login', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ username: 'admin', password: 'admin-demo' }) });
    const token = (await login.json()).token, original = runtime.policies.active.id;
    const headers = { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' };
    runtime.policies.compiler = path.join(dir, 'missing-compiler');
    const failed = await fetch(base + '/api/admin/compile', { method: 'POST', headers, body: JSON.stringify({ source: 'VERSION "1.0"' }) });
    assert.equal(failed.status, 422); assert.ok(!(await failed.text()).includes(dir));
    assert.equal(runtime.policies.active.id, original);
    const artifact = path.join(options.builds, original, 'policy.generated.js');
    fs.renameSync(artifact, artifact + '.saved');
    const reload = await fetch(base + '/api/admin/policy/reload', { method: 'POST', headers, body: JSON.stringify({ buildId: original }) });
    assert.equal(reload.status, 409); assert.ok(!(await reload.text()).includes(dir));
    const doc = await fetch(base + '/api/documents/alice-private', { headers });
    assert.equal(doc.status, 200); await doc.text();
    runtime.db.close(); dbClosed = true;
    const health = await fetch(base + '/api/health'); assert.equal(health.status, 503); await health.text();
    const unavailable = await fetch(base + '/api/documents/alice-private', { headers });
    assert.equal(unavailable.status, 503);
    assert.ok(!(await unavailable.text()).includes(dir));
    await assert.rejects(createRuntime(options)); // Missing active artifact prevents restart.
    await assert.rejects(createRuntime({ database: dir, builds: path.join(dir, 'invalid-db') }));
  } finally {
    await new Promise(resolve => server.close(resolve));
    if (!dbClosed) runtime.close();
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('build directory write failure releases compilation lock for recovery', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-build-recovery-'));
  const builds = path.join(dir, 'builds');
  const runtime = await createRuntime({ database: path.join(dir, 'db'), builds });
  const source = fs.readFileSync(path.resolve(__dirname, '../../../examples/runtime-demo.safe'), 'utf8');
  try {
    fs.renameSync(builds, builds + '-saved');
    fs.writeFileSync(builds, 'not a directory');
    try { await runtime.policies.compile(source, 'admin'); } catch { /* storage failure may reject */ }
    fs.unlinkSync(builds);
    fs.renameSync(builds + '-saved', builds);
    const recovered = await runtime.policies.compile(source, 'admin');
    assert.equal(recovered.ok, true, recovered.diagnostics);
  } finally { runtime.close(); fs.rmSync(dir, { recursive: true, force: true }); }
});
