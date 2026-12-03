const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const ts = require('typescript');
const { execFileSync } = require('node:child_process');
const root = path.resolve(__dirname, '..');
const context = { exports: {} };
vm.runInNewContext(ts.transpileModule(fs.readFileSync(path.join(root, 'runtime/frontend/src/rules.ts'), 'utf8'), { compilerOptions: { module: ts.ModuleKind.CommonJS, target: ts.ScriptTarget.ES2020 } }).outputText, context);
const { readRoute, writeRoute, builtins, rolesIn } = context.exports;
const source = fs.readFileSync(path.join(root, 'examples/runtime-demo.safe'), 'utf8');
const route = '/api/documents/:id';
const original = readRoute(source, route);
assert.equal(original.rules.length, 6);
assert.equal(original.fields.length, 3);
assert.equal(original.rules[0].owner, true);
assert.equal(original.rate, 60);
const roundtrip = writeRoute(source, route, original);
assert.deepEqual(readRoute(roundtrip, route), original);
assert.deepEqual(readRoute(roundtrip, '/api/documents/:id/export'), readRoute(source, '/api/documents/:id/export'));
assert.ok(roundtrip.includes('ALLOW * /api/admin/* ROLE admin'));
assert.throws(() => writeRoute(source, '/api/admin/*', original));
assert.throws(() => writeRoute(source, '/api/*', original));
assert.throws(() => writeRoute(source, '/api/x\nROLE hacker', original));
assert.throws(() => writeRoute(source.replace('resource.ownerId == request.user.id', 'resource.title == "custom"'), route, original));
assert.throws(() => writeRoute(source, '/api/example', { ...original, rules: [{ ...original.rules[0], roles: ['missing'] }] }));
assert.ok(rolesIn(source).includes('admin'));
const directory = fs.mkdtempSync(path.join(root, 'build/rule-builder-check-'));
const env = { ...process.env };
if (process.platform === 'win32') {
  for (const key of Object.keys(env)) if (key.toLowerCase() === 'path') delete env[key];
  env.PATH = `C:/Program Files/CodeBlocks/MinGW/bin;${process.env.PATH || process.env.Path || ''}`;
}
for (const [index, text] of [roundtrip, ...builtins.map(t => writeRoute(source, '/api/example', t.config))].entries()) {
  const file = path.join(directory, `${index}.safe`); fs.writeFileSync(file, text);
  execFileSync(path.join(root, 'build/compiler/safeapi.exe'), [file, '--semantic-only'], { env, stdio: 'pipe' });
}
console.log('PASS: policy round trip, ownership and field preservation, management protection, custom-condition refusal, injection checks, and all starter templates accepted by the real compiler.');

