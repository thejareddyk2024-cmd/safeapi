// Source-copy acceptance without modifying or deleting the existing workspace.
const fs = require('node:fs'), path = require('node:path');
const { spawnSync } = require('node:child_process');
const root = path.resolve(__dirname, '..');
fs.mkdirSync(path.join(root, 'build'), { recursive: true });
const destination = fs.mkdtempSync(path.join(root, 'build/m8-clean-'));
const entries = ['compiler', 'tests', 'scripts', 'examples', 'language', 'docs', 'runtime/backend', 'runtime/frontend',
  'CMakeLists.txt', 'package.json', 'package-lock.json', '.env.example', '.gitignore', 'README.md', 'MILESTONE_8_REPORT.md'];
const excluded = new Set(['node_modules', 'build', 'dist', 'data', 'test-results', 'playwright-report', '__pycache__']);
for (const entry of entries) fs.cpSync(path.join(root, entry), path.join(destination, entry), { recursive: true,
  filter: source => !path.relative(root, source).split(path.sep).some(part => excluded.has(part)) && path.basename(source) !== '.env' && !source.endsWith('.tsbuildinfo') });
console.log(`Fresh source directory: ${destination}`);
const r = spawnSync(process.execPath, ['scripts/verify-m8.cjs'], { cwd: destination, encoding: 'utf8', windowsHide: true, timeout: 1200000, maxBuffer: 20 * 1024 * 1024 });
fs.writeFileSync(path.join(root, 'build/m8-clean.log'), (r.stdout || '') + (r.stderr || '') + (r.error ? String(r.error) : ''));
fs.writeFileSync(path.join(root, 'build/m8-clean-result.json'), JSON.stringify({ destination, command: process.execPath, args: ['scripts/verify-m8.cjs'], exitCode: r.status, status: r.status === 0 ? 'PASS' : 'FAIL', note: 'Fresh source copy; no Git provenance is asserted.' }, null, 2));
console.log(r.stdout || ''); if (r.status !== 0) console.error(r.stderr || r.error || 'Clean gate failed');
process.exitCode = r.status === 0 ? 0 : 1;
