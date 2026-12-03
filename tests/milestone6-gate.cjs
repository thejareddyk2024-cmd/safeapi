// Run: node --test tests/milestone6-gate.cjs
// SAFEAPI_COMPILER may override the compiler path. Tests compile fresh artifacts.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const root = path.resolve(__dirname, '..');
const compiler = process.env.SAFEAPI_COMPILER || path.join(root, 'build/compiler', process.platform === 'win32' ? 'safeapi.exe' : 'safeapi');
const dir = fs.mkdtempSync(path.join(root, 'build/m6-gate-'));
let sequence = 0;
function run(args) {
  const env = { ...process.env };
  if (process.platform === 'win32') {
    for (const key of Object.keys(env)) if (key.toLowerCase() === 'path') delete env[key];
    env.PATH = `C:/Program Files/CodeBlocks/MinGW/bin;${process.env.PATH || process.env.Path || ''}`;
  }
  const result = spawnSync(compiler, args, { encoding: 'utf8', env });
  assert.equal(result.status, 0, `${result.error || ''}\n${result.stderr}`);
  return result.stdout;
}
function compile(source, optimized = true) {
  const input = path.join(dir, `${sequence++}.safe`);
  const output = `${input}.cjs`;
  fs.writeFileSync(input, source);
  run([input, '-f', 'js', '-o', output, ...(optimized ? [] : ['--no-optimize'])]);
  const syntax = spawnSync(process.execPath, ['--check', output], { encoding: 'utf8' });
  assert.equal(syntax.status, 0, syntax.stderr);
  return require(output);
}
const policy = `VERSION "1.0"
ROLE guest
ROLE user
ROLE admin EXTENDS user
API /data { REQUIRE AUTHENTICATION }
ALLOW GET /data ROLE user
DENY DELETE /data ROLE user
ALLOW FIELD id ON /data FOR ROLE user
`;
const context = (role = 'user', method = 'GET', route = '/data') => ({
  role, method, path: route, userId: 'u1', authenticated: true,
  resource: {}, params: {}, attrs: {}
});
async function invoke(module, identity, extras = {}) {
  const req = { method: 'GET', path: '/data', params: {}, body: { role: 'admin' } };
  const result = { next: false, status: 200 };
  const res = { status(code) { result.status = code; return this; }, json(body) { result.body = body; } };
  await module.createSafeAPIMiddleware({ getIdentity: () => identity, ...extras })(req, res, () => { result.next = true; });
  return result;
}
test('known guest-write violation produces a concrete counterexample', () => {
  const input = path.join(dir, 'violation.safe');
  fs.writeFileSync(input, 'VERSION "1.0"\nROLE guest\nALLOW POST /data ROLE guest\n');
  const results = JSON.parse(run([input, '-f', 'verify'])).verification_results;
  const violation = results.find(r => r.property.includes('write operations'));
  assert.equal(violation.status, 'CounterexampleFound');
  assert.ok(violation.counterexamples.some(c => c.method === 'POST' && c.route === '/data' && c.role === 'guest' && c.decision === 'ALLOW'));
});
test('generated JavaScript executes with allow, inheritance, deny and field decisions', () => {
  const m = compile(policy);
  assert.equal(m.safeapi_authorize(context()).allowed, true);
  assert.equal(m.safeapi_authorize(context('admin')).allowed, true);
  assert.equal(m.safeapi_authorize(context('guest')).allowed, false);
  assert.equal(m.safeapi_authorize(context('user', 'DELETE')).allowed, false);
  assert.equal(m.safeapi_authorize(context('user', 'GET', '/unknown')).allowed, false);
  assert.deepEqual(m.safeapi_authorizeFields(context(), ['id', 'secret']).map(f => f.allowed), [true, false]);
});
test('optimization preserves decisions across role, method and endpoint matrix', () => {
  const before = compile(policy, false), after = compile(policy);
  for (const role of ['', 'guest', 'user', 'admin', 'unknown'])
    for (const method of ['GET', 'POST', 'PUT', 'PATCH', 'DELETE', 'HEAD', 'OPTIONS'])
      for (const route of ['/data', '/unknown'])
        for (const authenticated of [false, true]) {
          const ctx = { ...context(role, method, route), authenticated };
          assert.equal(after.safeapi_authorize(ctx).allowed, before.safeapi_authorize(ctx).allowed, JSON.stringify(ctx));
        }
});
test('optimization preserves ALL allow when only DELETE is denied', () => {
  const source = 'VERSION "1.0"\nROLE user\nALLOW * /data ROLE user\nDENY DELETE /data ROLE user\n';
  const before = compile(source, false), after = compile(source);
  assert.equal(before.safeapi_authorize(context()).allowed, true);
  assert.equal(after.safeapi_authorize(context()).allowed, true);
});
test('middleware denies missing identity and unauthorized role, ignoring body role', async () => {
  const m = compile(policy);
  for (const identity of [null, { role: 'guest', userId: 'g', authenticated: true }]) {
    const result = await invoke(m, identity);
    assert.equal(result.next, false);
    assert.ok(result.status === 401 || result.status === 403);
  }
  assert.equal((await invoke(m, { role: 'user', userId: 'u1', authenticated: true })).next, true);
});
test('middleware rejects malformed authenticated identity', async () => {
  const result = await invoke(compile(policy), { role: 'user', authenticated: 'false' });
  assert.equal(result.next, false);
  assert.ok(result.status === 401 || result.status === 403);
});
test('middleware accepts documented synchronous trusted resource callback', async () => {
  const result = await invoke(compile(policy), { role: 'user', userId: 'u1', authenticated: true }, { getResource: () => ({ ownerId: 'u1' }) });
  assert.equal(result.next, true);
});
test('middleware denies when trusted resource loading throws or rejects', async () => {
  const m = compile(policy);
  for (const getResource of [() => { throw new Error('unavailable'); }, async () => { throw new Error('unavailable'); }]) {
    const result = await invoke(m, { role: 'user', userId: 'u1', authenticated: true }, { getResource });
    assert.equal(result.next, false);
    assert.equal(result.status, 403);
  }
});
