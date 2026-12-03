import { DatabaseSync } from 'node:sqlite';
import { randomUUID, createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync, existsSync } from 'node:fs';
import path from 'node:path';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import vm from 'node:vm';
import { projectRoot } from './database';

const exec = promisify(execFile);
export const artifacts = ['policy.generated.js', 'policy.manifest.json', 'policy.diagnostics.json', 'policy.analysis.json', 'policy.graph.json', 'policy.ir.json', 'policy.source-map.json', 'policy.original-ir.json', 'policy.verification.json'];
const compilerHashed = ['policy.generated.js', 'policy.ir.json', 'policy.graph.json', 'policy.analysis.json', 'policy.source-map.json'];
const sha = (text: string) => createHash('sha256').update(text).digest('hex');
// Exact Milestone 6 format, explicitly NOT SHA-256 or publisher authentication.
export function compilerIntegrity(text: string) {
  const mask = (1n << 64n) - 1n;
  let hash = 14695981039346656037n;
  for (const byte of Buffer.from(text)) hash = ((hash ^ BigInt(byte)) * 1099511628211n) & mask;
  return [hash, hash ^ 0xdeadbeefcafen, (hash * 6364136223846793005n) & mask, hash ^ 0xabcdef012345678n].map(n => n.toString(16).padStart(16, '0')).join('');
}
export interface Snapshot { id: string; module: any; ir: any; version: string }
export class PolicyService {
  active!: Snapshot;
  private busy = false;
  constructor(readonly db: DatabaseSync, readonly builds: string, readonly compiler: string) { mkdirSync(builds, { recursive: true }); }
  audit(action: string, principal: string | null, build: string | null, details = '') {
    this.db.prepare('INSERT INTO audit_events(created, action, principal, build_id, details) VALUES (?,?,?,?,?)').run(new Date().toISOString(), action, principal, build, details);
  }
  async invoke(args: string[]) {
    const env = { ...process.env };
    if (process.platform === 'win32') {
      for (const key of Object.keys(env)) if (key.toLowerCase() === 'path') delete env[key];
      env.PATH = `${path.dirname(process.execPath)};C:/Program Files/CodeBlocks/MinGW/bin;${process.env.PATH || process.env.Path || ''}`;
    }
    return exec(this.compiler, args, { env, timeout: 30000, maxBuffer: 8 * 1024 * 1024, windowsHide: true });
  }
  async initialize() {
    const state = this.db.prepare('SELECT active FROM policy_state WHERE singleton=1').get();
    if (state) this.active = this.load(String(state.active));
    else {
      const result = await this.compile(readFileSync(path.join(projectRoot, 'examples/runtime-demo.safe'), 'utf8'), 'bootstrap');
      if (!result.ok) throw new Error(`Default policy failed: ${result.diagnostics}`);
      this.activate(result.id, 'bootstrap');
    }
  }
  async compile(source: string, principal: string) {
    if (this.busy) throw new Error('Another compilation is running; try again');
    this.busy = true;
    const id = randomUUID(), directory = path.join(this.builds, id);
    const input = path.join(directory, 'source.safe');
    let diagnostics = '';
    try {
      mkdirSync(directory);
      writeFileSync(input, source);
      const compiled = await this.invoke([input, '-f', 'js', '--output-dir', directory]);
      diagnostics = compiled.stderr;
      for (const [name, args] of [
        ['policy.original-ir.json', ['--ir-only', '--no-optimize', '-f', 'ir']],
        ['policy.verification.json', ['-f', 'verify']]
      ] as [string, string[]][]) {
        const result = await this.invoke([input, ...args]);
        writeFileSync(path.join(directory, name), result.stdout);
      }
      await exec(process.execPath, ['--check', path.join(directory, 'policy.generated.js')], { timeout: 5000, windowsHide: true });
      const digests = Object.fromEntries(artifacts.map(name => [name, sha(readFileSync(path.join(directory, name), 'utf8'))]));
      this.db.prepare('INSERT INTO policy_builds VALUES (?,?,?,?,?,?,?)').run(id, new Date().toISOString(), 'valid', source, diagnostics, directory, JSON.stringify(digests));
      this.load(id); // Validate everything before allowing activation.
      const analysis = JSON.parse(readFileSync(path.join(directory, 'policy.analysis.json'), 'utf8'));
      for (const finding of analysis.findings) this.db.prepare('INSERT INTO findings VALUES (?,?)').run(id, JSON.stringify(finding));
      this.audit('compile.valid', principal, id);
      return { ok: true, id, diagnostics, activeChanged: false };
    } catch (error: any) {
      // Compiler diagnostics are user-visible; OS errors must not reveal host paths.
      diagnostics += error.stderr ? String(error.stderr).split(input).join('source.safe') : 'Compiler or artifact validation failed; candidate was not activated.';
      this.db.prepare('INSERT OR REPLACE INTO policy_builds VALUES (?,?,?,?,?,?,?)').run(id, new Date().toISOString(), 'failed', source, diagnostics, directory, '{}');
      this.audit('compile.failed', principal, id);
      return { ok: false, id, diagnostics, activeChanged: false };
    } finally { this.busy = false; }
  }
  load(id: string): Snapshot {
    const build = this.db.prepare('SELECT * FROM policy_builds WHERE id=? AND status=?').get(id, 'valid');
    if (!build) throw new Error('Valid build not found');
    const digests = JSON.parse(String(build.digests));
    const files: Record<string, string> = {};
    const buildDir = existsSync(String(build.directory)) ? String(build.directory) : path.join(this.builds, id);
    for (const name of artifacts) {
      files[name] = readFileSync(path.join(buildDir, name), 'utf8');
      if (sha(files[name]) !== digests[name]) throw new Error(`Artifact integrity mismatch: ${name}`);
      if (name.endsWith('.json')) JSON.parse(files[name]);
    }
    const manifest = JSON.parse(files['policy.manifest.json']);
    if (manifest.compiler_version !== '1.0.0' || manifest.language_version !== '1.0' || manifest.target !== 'javascript-esm') throw new Error('Incompatible compiler manifest');
    for (const name of compilerHashed) if (manifest.artifact_hashes[name] !== compilerIntegrity(files[name])) throw new Error(`Manifest mismatch: ${name}`);
    const context = vm.createContext({ module: { exports: {} } }, { codeGeneration: { strings: false, void: false, wasm: false } as any });
    new vm.Script(files['policy.generated.js']).runInContext(context, { timeout: 1000 });
    const module = context.module.exports;
    for (const name of ['createSafeAPIMiddleware', 'safeapi_authorize', 'safeapi_authorizeFields']) if (typeof module[name] !== 'function') throw new Error('Invalid middleware exports');
    if (module.safeapi_authorize(null).allowed !== false) throw new Error('Invalid fail-closed contract');
    const ir = JSON.parse(files['policy.ir.json']);
    return { id, module, ir, version: String(ir.version || id) };
  }
  activate(id: string, principal: string, action = 'policy.activate') {
    const candidate = this.load(id); // Any failure leaves current snapshot untouched.
    const admins = this.db.prepare("SELECT id FROM demo_users WHERE role='admin'").all();
    const managementRoutes = [
      ['GET', '/api/admin/policy'], ['GET', '/api/admin/audit'],
      ['GET', '/api/admin/traces'], ['GET', `/api/admin/builds/${id}`],
      ['GET', '/api/admin/templates'], ['POST', '/api/admin/templates'],
      ['POST', '/api/admin/compile'], ['POST', '/api/admin/policy/reload'],
      ['POST', '/api/admin/policy/rollback']
    ];
    for (const admin of admins) {
      for (const [method, route] of managementRoutes) {
        const decision = candidate.module.safeapi_authorize({
          method, path: route, role: 'admin', userId: String(admin.id),
          authenticated: true, resource: {}, params: {}
        });
        if (!decision.allowed) throw new Error('Policy would block dashboard administration. Preserve ALLOW * /api/admin/* ROLE admin before activation or rollback.');
      }
    }
    const previous = this.active?.id || null;
    this.db.exec('BEGIN IMMEDIATE');
    try {
      this.db.prepare('INSERT INTO policy_state VALUES (1,?,?) ON CONFLICT(singleton) DO UPDATE SET active=excluded.active,previous=excluded.previous').run(id, previous === id ? this.status().previous : previous);
      this.audit(action, principal, id);
      this.db.exec('COMMIT');
    } catch (error) { this.db.exec('ROLLBACK'); throw error; }
    this.active = candidate; // Synchronous atomic reference swap; in-flight requests retain snapshots.
    return this.status();
  }
  rollback(principal: string) {
    const previous = this.status().previous;
    if (!previous) throw new Error('No previous policy');
    return this.activate(String(previous), principal, 'policy.rollback');
  }
  status() {
    const state = this.db.prepare('SELECT active,previous FROM policy_state WHERE singleton=1').get();
    return { active: state?.active || null, previous: state?.previous || null, version: this.active?.version || null, latest: this.db.prepare('SELECT id,created,status,diagnostics FROM policy_builds ORDER BY rowid DESC LIMIT 1').get() || null };
  }
  inspect(id: string) {
    const row = this.db.prepare('SELECT id,created,status,source,diagnostics,directory FROM policy_builds WHERE id=?').get(id);
    if (!row) throw new Error('Build not found');
    const { directory, ...publicRow } = row;
    const buildDir = existsSync(String(directory)) ? String(directory) : path.join(this.builds, id);
    const result: Record<string, any> = { ...publicRow, artifacts: {} };
    if (row.status === 'valid') {
      this.load(id);
      for (const name of artifacts) {
        const text = readFileSync(path.join(buildDir, name), 'utf8');
        result.artifacts[name] = name.endsWith('.json') ? JSON.parse(text) : text;
      }
    }
    return result;
  }
  async inspectFrontend(id: string) {
    const row = this.db.prepare('SELECT source,directory FROM policy_builds WHERE id=?').get(id);
    if (!row) throw new Error('Build not found');
    const buildDir = existsSync(String(row.directory)) ? String(row.directory) : path.join(this.builds, id);
    const input = path.join(buildDir, 'source.safe');
    if (readFileSync(input, 'utf8') !== row.source) throw new Error('Build source integrity mismatch');
    const result = await this.invoke([input, '--inspect-front-end']);
    return { ...JSON.parse(result.stdout), buildId: id };
  }
}

