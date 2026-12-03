const fs = require('node:fs'), path = require('node:path'), assert = require('node:assert/strict');
const { spawnSync } = require('node:child_process');
const root = path.resolve(__dirname, '..');
const names = ['ARCHITECTURE', 'COMPILER_DESIGN', 'LANGUAGE_SPEC', 'SECURITY_MODEL', 'THREAT_MODEL', 'ALGORITHMS', 'API_REFERENCE', 'TESTING', 'BENCHMARKS', 'DEMO_GUIDE', 'RESEARCH_AND_LIMITATIONS'];
for (const name of names) {
  const file = path.join(root, 'docs', name + '.md'), content = fs.readFileSync(file, 'utf8');
  assert.ok(content.length > 200, file);
  for (const match of content.matchAll(/\]\(([^)#]+)(?:#[^)]*)?\)/g)) {
    if (/^https?:/.test(match[1])) continue;
    assert.ok(fs.existsSync(path.resolve(path.dirname(file), match[1])), `${file}: broken link ${match[1]}`);
  }
}
const env = { ...process.env };
if (process.platform === 'win32') {
  for (const k of Object.keys(env)) if (k.toLowerCase() === 'path') delete env[k];
  env.PATH = `C:/Program Files/CodeBlocks/MinGW/bin;${process.env.PATH || process.env.Path || ''}`;
}
const exe = process.env.SAFEAPI_COMPILER || path.join(root, 'build/compiler', process.platform === 'win32' ? 'safeapi.exe' : 'safeapi');
const out = path.join(root, 'build/example-check'); fs.mkdirSync(out, { recursive: true });
for (const name of fs.readdirSync(path.join(root, 'examples')).filter(n => n.endsWith('.safe'))) {
  const r = spawnSync(exe, [path.join(root, 'examples', name), '-f', 'js', '--output-dir', path.join(out, name)], { env, encoding: 'utf8', timeout: 30000 });
  fs.writeFileSync(path.join(out, name + '.log'), (r.stdout || '') + (r.stderr || ''));
  assert.equal(r.status, 0, `${name}: ${r.error || r.stderr}`);
  for (const artifact of fs.readdirSync(path.join(out, name)).filter(n => n.endsWith('.json'))) JSON.parse(fs.readFileSync(path.join(out, name, artifact), 'utf8'));
  console.log(`${name}: compiled successfully (security findings may be intentional)`);
}
console.log('Documentation files, local links, example compilation and artifact JSON checked. Prose review remains manual.');
