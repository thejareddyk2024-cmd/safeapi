const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { createRuntime } = require('../dist/app');
const source = fs.readFileSync(path.resolve(__dirname, '../../../examples/runtime-demo.safe'), 'utf8');

test('Milestone 7: actual compiler, SQLite and HTTP enforcement', async t => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-m7-'));
  const options = { database: path.join(temporary, 'test.db'), builds: path.join(temporary, 'builds') };
  let runtime = await createRuntime(options);
  let server, base;
  async function start() { server = runtime.app.listen(0, '127.0.0.1'); await new Promise(resolve => server.once('listening', resolve)); base = `http://127.0.0.1:${server.address().port}`; }
  async function stop() { await new Promise(resolve => server.close(resolve)); runtime.close(); }
  await start();
  const tokens = {};
  async function request(route, identity = 'alice', method = 'GET', body, raw = false) {
    const response = await fetch(base + route, { method, headers: { ...(tokens[identity] ? { Authorization: `Bearer ${tokens[identity]}` } : {}), ...(body !== undefined ? { 'Content-Type': 'application/json' } : {}) }, body: body === undefined ? undefined : raw ? body : JSON.stringify(body) });
    const text = await response.text();
    return { status: response.status, body: text ? JSON.parse(text) : null, requestId: response.headers.get('x-request-id') };
  }
  let original, goodBuild, traceId;
  try {
    await t.test('health is live and SQLite is ready', async () => { const r = await request('/api/health', 'none'); assert.equal(r.status, 200); assert.equal(r.body.database, 'ready'); original = r.body.policy; });
    await t.test('login validates credentials, expiry and forged tokens', async () => {
      assert.equal((await request('/api/auth/login', 'none', 'POST', { username: 'alice', password: 'wrong', role: 'admin' })).status, 401);
      for (const name of ['alice', 'bob', 'admin', 'guest', 'manager']) {
        const r = await request('/api/auth/login', 'none', 'POST', { username: name, password: `${name}-demo`, role: 'admin' });
        assert.equal(r.status, 200); tokens[name] = r.body.token;
        if (name === 'alice') assert.equal(r.body.role, 'user');
      }
      assert.equal((await request('/api/profile', 'none')).status, 401);
      tokens.forged = 'a'.repeat(64); assert.equal((await request('/api/profile', 'forged')).status, 401);
      const expiry = await request('/api/auth/login', 'none', 'POST', { username: 'alice', password: 'alice-demo' });
      tokens.expired = expiry.body.token;
      const hash = require('node:crypto').createHash('sha256').update(tokens.expired).digest('hex');
      runtime.db.prepare('UPDATE sessions SET expires=0 WHERE token_hash=?').run(hash);
      assert.equal((await request('/api/profile', 'expired')).status, 401);
    });
    await t.test('Alice reads own document, cannot read Bob, spoof ownership, or view secrets', async () => {
      const own = await request('/api/documents/alice-private'); assert.equal(own.status, 200); assert.equal(own.body.id, 'alice-private'); assert.equal(own.body.secret, undefined); assert.equal(own.body.ownerId, undefined);
      const other = await request('/api/documents/bob-private'); assert.equal(other.status, 403); traceId = other.requestId;
      assert.equal((await request('/api/documents/bob-private', 'alice', 'PATCH', { ownerId: 'alice' })).status, 403);
      assert.equal((await request('/api/documents/alice-private?fields=secret')).status, 403);
      assert.equal((await request('/api/documents/alice-private?fields=id,title')).status, 200);
      assert.equal((await request('/api/documents/alice-private?fields=title&fields=secret')).status, 400);
      const list = await request('/api/documents'); assert.deepEqual(list.body.documents.map(d => d.id), ['alice-private']); assert.equal(list.body.documents[0].secret, undefined);
      const exported = await request('/api/documents/alice-private/export'); assert.equal(exported.status, 200); assert.equal(exported.body.secret, undefined);
      assert.equal((await request('/api/documents/bob-private/export')).status, 403);
    });
    await t.test('field writes and immutable ownership are enforced', async () => {
      assert.equal((await request('/api/documents/alice-private', 'alice', 'PATCH', { title: 'Updated by Alice' })).status, 200);
      for (const body of [{ ownerId: 'bob' }, { secret: 'overwrite' }, { id: 'bob-private' }, { role: 'admin' }]) assert.equal((await request('/api/documents/alice-private', 'alice', 'PATCH', body)).status, 403);
      assert.equal(runtime.db.prepare('SELECT ownerId FROM documents WHERE id=?').get('alice-private').ownerId, 'alice');
      assert.equal((await request('/api/documents/alice-private', 'alice', 'PATCH', '{', true)).status, 400);
    });
    await t.test('admin, inheritance, explicit and default denies', async () => {
      assert.equal((await request('/api/admin/documents')).status, 403);
      assert.equal((await request('/api/admin/compile', 'alice', 'POST', { source })).status, 403);
      assert.equal((await request('/api/admin/documents', 'admin')).status, 200);
      assert.equal((await request('/api/documents/bob-private', 'admin')).body.secret, 'Sensitive financial data for bob');
      assert.equal((await request('/api/documents/manager-private', 'manager')).status, 200);
      const explicit = await request('/api/documents/alice-private', 'guest', 'DELETE');
      assert.equal(explicit.status, 403);
      const explicitTrace = runtime.db.prepare('SELECT * FROM traces WHERE request_id=?').get(explicit.requestId);
      assert.match(explicitTrace.reason, /DENY rule/);
      assert.ok(JSON.parse(explicitTrace.source).line > 0);
      assert.equal((await request('/api/documents/alice-private', 'alice', 'DELETE')).status, 403);
      assert.equal((await request('/api/unknown')).status, 403);
      assert.equal((await request('/api/documents/missing', 'admin')).status, 404);
      assert.equal((await request('/api/documents/%zz', 'admin')).status, 400);
    });
    await t.test('invalid compilation and reload retain the active policy', async () => {
      const bad = await request('/api/admin/compile', 'admin', 'POST', { source: 'INVALID POLICY' });
      assert.equal(bad.status, 422); assert.match(bad.body.diagnostics, /error/i);
      assert.equal((await request('/api/admin/policy/reload', 'admin', 'POST', { buildId: bad.body.id })).status, 409);
      assert.equal((await request('/api/admin/policy', 'admin')).body.active, original);
      assert.equal((await request('/api/documents/alice-private')).status, 200);
    });
    await t.test('real compilation returns artifacts; activation changes enforcement; rollback restores it', async () => {
      const compiled = await request('/api/admin/compile', 'admin', 'POST', { source: source + '\nDENY GET /api/documents/:id ROLE user\n' });
      assert.equal(compiled.status, 201, compiled.body.diagnostics); goodBuild = compiled.body.id;
      assert.equal((await request('/api/admin/policy', 'admin')).body.active, original);
      const build = (await request(`/api/admin/builds/${goodBuild}`, 'admin')).body;
      assert.ok(build.artifacts['policy.analysis.json'].findings.length > 0);
      assert.ok(build.artifacts['policy.graph.json'].nodes.length > 0);
      assert.ok(build.artifacts['policy.generated.js'].includes('createSafeAPIMiddleware'));
      assert.ok(build.artifacts['policy.verification.json'].verification_results.length > 0);
      assert.equal((await request('/api/admin/policy/reload', 'admin', 'POST', { buildId: goodBuild })).status, 200);
      assert.equal((await request('/api/documents/alice-private')).status, 403);
      assert.equal((await request('/api/admin/policy/rollback', 'admin', 'POST', {})).status, 200);
      assert.equal((await request('/api/documents/alice-private')).status, 200);
    });
    await t.test('tampered artifact bundle cannot activate', async () => {
      fs.appendFileSync(path.join(options.builds, goodBuild, 'policy.generated.js'), '\n// tampered');
      assert.equal((await request('/api/admin/policy/reload', 'admin', 'POST', { buildId: goodBuild })).status, 409);
      assert.equal((await request('/api/admin/policy', 'admin')).body.active, original);
    });
    await t.test('rate limit is taken from the compiled policy', async () => {
      const build = await request('/api/admin/compile', 'admin', 'POST', { source: source.replace('60 PER MINUTE', '2 PER MINUTE') });
      assert.equal(build.status, 201, build.body.diagnostics);
      assert.equal((await request('/api/admin/policy/reload', 'admin', 'POST', { buildId: build.body.id })).status, 200);
      assert.equal((await request('/api/documents/alice-private')).status, 200);
      assert.equal((await request('/api/documents/alice-private')).status, 200);
      assert.equal((await request('/api/documents/alice-private')).status, 429);
      assert.equal((await request('/api/admin/policy/rollback', 'admin', 'POST', {})).status, 200);
    });
    await t.test('traces correlate to requests and persist through runtime restart', async () => {
      const trace = await request(`/api/trace/${traceId}`); assert.equal(trace.status, 200); assert.equal(trace.body.allowed, 0); assert.equal(trace.body.policy_version, original);
      assert.equal((await request(`/api/trace/${traceId}`, 'bob')).status, 404);
      const before = (await request('/api/admin/audit', 'admin')).body.events;
      assert.ok(before.some(e => e.action === 'policy.rollback'));
      assert.ok(!JSON.stringify(before).includes(tokens.alice));
      await stop(); runtime = await createRuntime(options); await start();
      assert.equal((await request(`/api/trace/${traceId}`)).body.request_id, traceId);
      assert.equal((await request('/api/admin/policy', 'admin')).body.active, original);
      assert.equal((await request('/api/documents/alice-private')).body.title, 'Updated by Alice');
    });
  } finally { await stop(); fs.rmSync(temporary, { recursive: true, force: true }); }
});
