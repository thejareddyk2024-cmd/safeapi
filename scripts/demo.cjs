// Isolated, executable faculty demo. Expected HTTP statuses are asserted.
const fs = require('node:fs'), os = require('node:os'), path = require('node:path');
const assert = require('node:assert/strict');
const { createRuntime } = require('../runtime/backend/dist/app');
const root = path.resolve(__dirname, '..');
(async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-demo-'));
  const runtime = await createRuntime({ database: path.join(dir, 'demo.db'), builds: path.join(dir, 'builds') });
  const server = runtime.app.listen(0, '127.0.0.1');
  await new Promise(r => server.once('listening', r));
  const base = `http://127.0.0.1:${server.address().port}`, tokens = {}, observations = [];
  const out = path.join(root, 'build/demo'); fs.mkdirSync(out, { recursive: true });
  async function request(route, user, method, body, expected) {
    const response = await fetch(base + route, { method, headers: { 'Content-Type': 'application/json', ...(tokens[user] ? { Authorization: `Bearer ${tokens[user]}` } : {}) }, body: body === undefined ? undefined : JSON.stringify(body) });
    const data = await response.json();
    assert.equal(response.status, expected, JSON.stringify(data));
    observations.push({ route, user, method, expected, observed: response.status, requestId: response.headers.get('x-request-id') });
    console.log(`${user} ${method} ${route}: ${response.status} (expected ${expected})`);
    return data;
  }
  try {
    for (const user of ['alice', 'admin']) tokens[user] = (await request('/api/auth/login', user, 'POST', { username: user, password: `${user}-demo` }, 200)).token;
    const source = fs.readFileSync(path.join(root, 'examples/runtime-demo.safe'), 'utf8');
    const input = path.join(dir, 'source.safe'); fs.writeFileSync(input, source);
    for (const [name, args] of [['tokens.txt', ['--lex-only']], ['parser.txt', ['--parse-only']]]) {
      const r = await runtime.policies.invoke([input, ...args]); fs.writeFileSync(path.join(out, name), r.stdout);
    }
    const compiled = await request('/api/admin/compile', 'admin', 'POST', { source }, 201);
    const inspected = await request(`/api/admin/builds/${compiled.id}`, 'admin', 'GET', undefined, 200);
    fs.writeFileSync(path.join(out, 'artifacts.json'), JSON.stringify(inspected.artifacts, null, 2));
    const violation = await request('/api/admin/compile', 'admin', 'POST', { source: fs.readFileSync(path.join(root, 'examples/demo-counterexample.safe'), 'utf8') }, 201);
    const verification = (await request(`/api/admin/builds/${violation.id}`, 'admin', 'GET', undefined, 200)).artifacts['policy.verification.json'];
    assert.ok(verification.verification_results.some(r => r.status === 'CounterexampleFound'));
    fs.writeFileSync(path.join(out, 'counterexample.json'), JSON.stringify(verification, null, 2));
    await request('/api/documents/alice-private', 'alice', 'GET', undefined, 200);
    await request('/api/documents/bob-private', 'alice', 'GET', undefined, 403);
    await request('/api/documents/alice-private', 'alice', 'PATCH', { secret: 'blocked' }, 403);
    const original = runtime.policies.active.id;
    const changed = await request('/api/admin/compile', 'admin', 'POST', { source: source + '\nDENY GET /api/documents/:id ROLE user\n' }, 201);
    await request('/api/admin/policy/reload', 'admin', 'POST', { buildId: changed.id }, 200);
    await request('/api/documents/alice-private', 'alice', 'GET', undefined, 403);
    const failed = await request('/api/admin/compile', 'admin', 'POST', { source: 'INVALID POLICY' }, 422);
    await request('/api/admin/policy/reload', 'admin', 'POST', { buildId: failed.id }, 409);
    assert.equal(runtime.policies.active.id, changed.id);
    await request('/api/admin/policy/rollback', 'admin', 'POST', {}, 200);
    assert.equal(runtime.policies.active.id, original);
    await request('/api/documents/alice-private', 'alice', 'GET', undefined, 200);
    for (const type of ['traces', 'audit']) fs.writeFileSync(path.join(out, `${type}.json`), JSON.stringify(await request(`/api/admin/${type}`, 'admin', 'GET', undefined, 200), null, 2));
    fs.writeFileSync(path.join(out, 'observations.json'), JSON.stringify(observations, null, 2));
    console.log(`Observed results and real artifacts saved to ${out}. No bearer tokens saved.`);
  } finally { await new Promise(r => server.close(r)); runtime.close(); fs.rmSync(dir, { recursive: true, force: true }); }
})().catch(e => { console.error(e); process.exitCode = 1; });
