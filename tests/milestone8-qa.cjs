const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const root = path.resolve(__dirname, '..');
const env = { ...process.env };
if (process.platform === 'win32') {
  for (const k of Object.keys(env)) if (k.toLowerCase() === 'path') delete env[k];
  env.PATH = `C:/Program Files/CodeBlocks/MinGW/bin;${process.env.PATH || process.env.Path || ''}`;
}
const exe = name => path.join(root, 'build/compiler', name + (process.platform === 'win32' ? '.exe' : ''));
const dir = fs.mkdtempSync(path.join(root, 'build/m8-qa-'));
const run = (name, args) => spawnSync(exe(name), args, { env, encoding: 'utf8', timeout: 10000, maxBuffer: 4 * 1024 * 1024 });
test('512 seeded expression decisions agree: reference, optimized IR, generated Node', () => {
  const result = run('safeapi_equivalence', [dir]);
  assert.equal(result.status, 0, result.stderr);
  const generated = require(path.join(dir, 'generated.cjs'));
  const cases = JSON.parse(fs.readFileSync(path.join(dir, 'cases.json')));
  assert.equal(cases.length, 512);
  for (const c of cases) assert.equal(generated.safeapi_authorize(c.ctx).allowed, c.expected, JSON.stringify(c));
});
test('seeded malformed policy corpus terminates without compiler crash', () => {
  let state = 20261019;
  const rng = () => (state = (Math.imul(state, 1664525) + 1013904223) >>> 0);
  const fragments = ['ALLOW', 'ROLE', '{', '}', '(', ')', 'IF', '==', '"unterminated', '/x', 'NOT', '*', 'user', 'true'];
  for (let i = 0; i < 80; i++) {
    let source = 'VERSION "1.0"\n';
    for (let j = 0; j < 30; j++) source += fragments[rng() % fragments.length] + ' ';
    const input = path.join(dir, `fuzz-${i}.safe`); fs.writeFileSync(input, source);
    const result = run('safeapi', [input, '--parse-only']);
    assert.ok(result.status === 0 || result.status === 1, `seed ${i}: ${result.error || result.stderr}`);
  }
});
test('quoted and multiline metadata produce parseable IR and inert JS comments', () => {
  const input = path.join(dir, 'escaping.safe');
  fs.writeFileSync(input, 'VERSION "line\\nthrow new Error(123);//"\nROLE user\nAPI /x { DESCRIPTION "quoted \\"text\\"" }\nALLOW GET /x ROLE user\n');
  const result = run('safeapi', [input, '-f', 'js', '--output-dir', path.join(dir, 'escaping')]);
  assert.equal(result.status, 0, result.stderr);
  const ir = JSON.parse(fs.readFileSync(path.join(dir, 'escaping/policy.ir.json')));
  assert.equal(ir.version, 'line\nthrow new Error(123);//');
  assert.equal(require(path.join(dir, 'escaping/policy.generated.js')).safeapi_authorize({ method: 'GET', path: '/x', role: 'user' }).allowed, true);
});
