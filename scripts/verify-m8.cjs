const fs = require('node:fs'), path = require('node:path');
const { spawnSync } = require('node:child_process');
const root = path.resolve(__dirname, '..');
const logs = path.join(root, 'build/m8-acceptance'); fs.mkdirSync(logs, { recursive: true });
const npm = process.env.npm_execpath || path.join(path.dirname(process.execPath), 'node_modules/npm/bin/npm-cli.js');
const steps = [['milestone7', ['run', 'verify:milestone7']], ['qa', ['run', 'test:qa']], ['docs-examples', ['run', 'check:docs']], ['demo', ['run', 'demo']]];
const results = steps.map(([name, args]) => ({ name, command: process.execPath, args: [npm, ...args], status: 'NOT RUN', exitCode: null }));
for (const step of results) {
  const start = Date.now();
  const r = spawnSync(step.command, step.args, { cwd: root, encoding: 'utf8', windowsHide: true, timeout: 900000, maxBuffer: 20 * 1024 * 1024 });
  step.exitCode = r.status; step.status = r.status === 0 ? 'PASS' : 'FAIL'; step.durationMs = Date.now() - start;
  fs.writeFileSync(path.join(logs, step.name + '.log'), (r.stdout || '') + (r.stderr || '') + (r.error ? String(r.error) : ''));
  if (step.name === 'milestone7' && fs.existsSync(path.join(root, 'build/m7-acceptance'))) fs.cpSync(path.join(root, 'build/m7-acceptance'), path.join(logs, 'milestone7'), { recursive: true });
  console.log(`${step.name}: ${step.status}, exit ${r.status}`);
  if (r.status !== 0) { console.error((r.stdout || '').slice(-4000) + (r.stderr || '').slice(-2000)); process.exitCode = 1; break; }
}
fs.writeFileSync(path.join(logs, 'results.json'), JSON.stringify({ recordedAt: new Date().toISOString(), results,
  limitations: { gitCheckout: fs.existsSync(path.join(root, '.git')) ? 'Git metadata present; cleanliness not asserted' : 'BLOCKED: supplied source has no Git metadata', sanitizers: 'NOT RUN by this gate; see documented platform probe', benchmarks: 'NOT RUN by this gate; run npm run benchmark separately' } }, null, 2));
