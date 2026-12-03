const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { createRuntime } = require('../dist/app');
test('templates validate, require authorization, update in place and persist after restart', async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-templates-'));
  const options = { database: path.join(temporary, 'test.db'), builds: path.join(temporary, 'builds') };
  let runtime, server, base;
  async function start() { runtime = await createRuntime(options); server = runtime.app.listen(0, '127.0.0.1'); await new Promise(resolve => server.once('listening', resolve)); base = `http://127.0.0.1:${server.address().port}`; }
  async function stop() { if (server) await new Promise(resolve => server.close(resolve)); runtime?.close(); server = undefined; runtime = undefined; }
  async function call(route, method = 'GET', token = '', body) { return fetch(base + route, { method, headers: { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' }, body: body === undefined ? undefined : JSON.stringify(body) }); }
  try {
    await start();
    const login = async username => (await (await call('/api/auth/login', 'POST', '', { username, password: `${username}-demo` })).json()).token;
    const admin = await login('admin'), alice = await login('alice');
    const template = { name: 'Team read', description: 'Read for team members', config: { auth: true, rate: 60, unit: 'MINUTE', rules: [{ effect: 'ALLOW', method: 'GET', roles: ['user'], owner: false }], fields: [] } };
    assert.equal((await call('/api/admin/templates', 'POST', alice, template)).status, 403);
    assert.equal((await call('/api/admin/templates', 'POST', admin, { ...template, config: { ...template.config, rules: [null] } })).status, 400);
    const created = await call('/api/admin/templates', 'POST', admin, template); assert.equal(created.status, 201);
    const { id } = await created.json();
    assert.equal((await call('/api/admin/templates', 'POST', admin, { ...template, id, name: 'Updated team rules' })).status, 201);
    await stop(); await start();
    const saved = (await (await call('/api/admin/templates', 'GET', admin)).json()).templates;
    assert.equal(saved.length, 1); assert.equal(saved[0].id, id); assert.equal(saved[0].name, 'Updated team rules'); assert.deepEqual(saved[0].config, template.config);
  } finally { await stop(); fs.rmSync(temporary, { recursive: true, force: true }); }
});
