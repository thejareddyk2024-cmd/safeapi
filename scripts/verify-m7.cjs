// Reproducible final gate. Browser binaries must be installed first.
const { spawnSync } = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const root = path.resolve(__dirname, '..');
const logs = path.join(root, 'build/m7-acceptance');
fs.mkdirSync(logs, { recursive: true });
const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'safeapi-seed-'));
const env = { ...process.env, DATABASE_PATH: path.join(temporary, 'seed.db') };
if (process.platform === 'win32') {
  for (const key of Object.keys(env)) if (key.toLowerCase() === 'path') delete env[key];
  env.PATH = `${path.dirname(process.execPath)};C:/Program Files/CMake/bin;C:/Program Files/CodeBlocks/MinGW/bin;${process.env.PATH || process.env.Path || ''}`;
}
const npm = process.env.npm_execpath || path.join(path.dirname(process.execPath), 'node_modules/npm/bin/npm-cli.js');
const compiler = process.env.SAFEAPI_COMPILER || path.join(root, 'build/compiler', process.platform === 'win32' ? 'safeapi.exe' : 'safeapi');
const steps = [
  ['install', process.execPath, [npm, 'ci']],
  ['compiler-build', process.execPath, [npm, 'run', 'build:compiler']],
  ['compiler-help', compiler, ['--help']],
  ['compiler-version', compiler, ['--version']],
  ['cpp-tests', process.execPath, [npm, 'run', 'test:compiler']],
  ['milestone6-node', process.execPath, [npm, 'run', 'test:milestone6']],
  ['backend-build-tests', process.execPath, [npm, 'run', 'test:backend']],
  ['frontend-build', process.execPath, [npm, 'run', 'build:frontend']],
  ['migration-seed', process.execPath, [npm, 'run', 'db:init']],
  ['server-smoke', process.execPath, ['scripts/smoke-m7.cjs']],
  ['browser-tests', process.execPath, [npm, 'run', 'test:frontend']]
];
const results = [];
try {
  for (const [name, command, args] of steps) {
    const result = spawnSync(command, args, { cwd: root, env, encoding: 'utf8', windowsHide: true, timeout: 300000, maxBuffer: 20 * 1024 * 1024 });
    const output = (result.stdout || '') + (result.stderr || '') + (result.error ? String(result.error) : '');
    fs.writeFileSync(path.join(logs, name + '.log'), output);
    results.push({ name, command, args, exitCode: result.status, log: name + '.log' });
    console.log(`${name}: exit ${result.status}`);
    if (result.status !== 0) { console.error(output.slice(-6000)); process.exitCode = 1; break; }
  }
} finally { fs.writeFileSync(path.join(logs, 'results.json'), JSON.stringify(results, null, 2)); fs.rmSync(temporary, { recursive: true, force: true }); }
