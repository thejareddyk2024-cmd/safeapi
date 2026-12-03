import express, { Request, Response, NextFunction } from 'express';
import cors from 'cors';
import path from 'node:path';
import { randomBytes, randomUUID, createHash, timingSafeEqual } from 'node:crypto';
import { openDatabase, passwordHash, projectRoot } from './database';
import { PolicyService, Snapshot } from './policy';
import { simulate } from './simulator';

class HttpError extends Error { constructor(public status: number, message: string) { super(message); } }
const policyError = (error: any) => /^(Policy would block dashboard administration\.|Valid build not found|Build not found|No previous policy|Incompatible compiler manifest|Invalid middleware exports|Invalid fail-closed contract|Artifact integrity mismatch:|Manifest mismatch:)/.test(error.message || '') ? error.message : 'Policy artifact unavailable or invalid';
const tokenHash = (token: string) => createHash('sha256').update(token).digest('hex');
const asyncRoute = (fn: (req: Request, res: Response, next: NextFunction) => any) => (req: Request, res: Response, next: NextFunction) => Promise.resolve(fn(req, res, next)).catch(next);
function matches(pattern: string, route: string) {
  return new RegExp('^' + pattern.split('/').map(p => p === '*' ? '.*' : p.startsWith(':') ? '[^/]+' : p.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('/') + '$').test(route);
}
export async function createRuntime(options: { database: string; builds: string; compiler?: string }) {
  const db = openDatabase(options.database);
  const policies = new PolicyService(db, path.resolve(options.builds), options.compiler || path.join(projectRoot, 'build/compiler', process.platform === 'win32' ? 'safeapi.exe' : 'safeapi'));
  try { await policies.initialize(); } catch (error) { db.close(); throw error; }
  const app = express();
  app.disable('x-powered-by');
  app.use(cors({ origin: ['http://localhost:5173', 'http://127.0.0.1:5173'], exposedHeaders: ['X-Request-Id', 'X-Policy-Id'] }));
  const rate = new Map<string, { count: number; until: number }>();
  function limited(key: string, max: number, window: number) {
    const now = Date.now();
    if (rate.size > 1000) for (const [k, value] of rate) if (value.until < now) rate.delete(k);
    let value = rate.get(key);
    if (!value || value.until <= now) { value = { count: 0, until: now + window }; rate.set(key, value); }
    return ++value.count > max;
  }
  app.use((req, res, next) => {
    res.locals.requestId = randomUUID();
    res.setHeader('X-Request-Id', res.locals.requestId);
    res.on('finish', () => {
      if (!req.originalUrl.startsWith('/api/') || req.path === '/api/health') return;
      const decision = res.locals.decision || {}, snapshot: Snapshot | undefined = res.locals.snapshot;
      const allowed = res.statusCode < 400;
      try {
      db.prepare('INSERT INTO traces VALUES (?,?,?,?,?,?,?,?,?,?,?)').run(res.locals.requestId, new Date().toISOString(), req.method, req.path, res.locals.identity?.userId || null, Number(allowed), res.statusCode, res.locals.reason || decision.reason || (allowed ? 'Completed' : 'Request rejected'), snapshot?.id || null, decision.ruleId || 0, JSON.stringify(decision.src || null));
      policies.audit(allowed ? 'request.allow' : 'request.deny', res.locals.identity?.userId || null, snapshot?.id || null, JSON.stringify({ requestId: res.locals.requestId, status: res.statusCode }));
      } catch {
        // A post-response logging failure must not become an uncaught exception.
        console.error('Audit persistence unavailable');
      }
    });
    next();
  });
  app.use(express.json({ limit: '128kb', strict: true }));
  app.use((req, _res, next) => {
    if (!req.path.startsWith('/api/') || req.path === '/api/health') return next();
    try { db.prepare('SELECT 1').get(); next(); }
    catch { next(new HttpError(503, 'Database unavailable')); }
  });
  app.get('/api/health', (_req, res) => {
    try { db.prepare('SELECT 1').get(); res.json({ status: 'ok', database: 'ready', policy: policies.active.id }); }
    catch { res.status(503).json({ status: 'unavailable', database: 'unavailable' }); }
  });
  app.get('/health', (_req, res) => res.redirect('/api/health'));
  app.get('/api/auth/identities', (_req, res) => res.json({ identities: db.prepare('SELECT username FROM demo_users ORDER BY username').all(), mode: 'local-demo' }));
  app.post('/api/auth/login', (req, res, next) => {
    if (limited(`login:${req.ip}`, 20, 60000)) return next(new HttpError(429, 'Too many login attempts'));
    const { username, password } = req.body || {};
    if (typeof username !== 'string' || typeof password !== 'string' || username.length > 50 || password.length > 200) return next(new HttpError(400, 'Username and password required'));
    const user = db.prepare('SELECT * FROM demo_users WHERE username=?').get(username);
    const expected = Buffer.from(user ? String(user.password_hash) : passwordHash('invalid', 'invalid'), 'hex');
    if (!timingSafeEqual(expected, Buffer.from(passwordHash(username, password), 'hex')) || !user) return next(new HttpError(401, 'Invalid credentials'));
    const token = randomBytes(32).toString('hex'), expires = Date.now() + 3600000;
    db.prepare('DELETE FROM sessions WHERE expires <= ?').run(Date.now());
    db.prepare('INSERT INTO sessions VALUES (?,?,?)').run(tokenHash(token), user.id, expires);
    res.locals.identity = { userId: user.id };
    res.json({ token, expires, username: user.username, role: user.role });
  });
  app.use(asyncRoute(async (req, res, next) => {
    if (!req.path.startsWith('/api/')) return next();
    const snapshot = policies.active;
    res.locals.snapshot = snapshot;
    res.setHeader('X-Policy-Id', snapshot.id);
    const match = /^Bearer ([a-f0-9]{64})$/.exec(req.headers.authorization || '');
    const user = match ? db.prepare('SELECT u.id,u.role FROM sessions s JOIN demo_users u ON s.user_id=u.id WHERE s.token_hash=? AND s.expires>?').get(tokenHash(match[1]), Date.now()) : null;
    if (!user) throw new HttpError(401, 'Authentication required');
    const identity = { userId: String(user.id), role: String(user.role), authenticated: true };
    res.locals.identity = identity;
    const documentMatch = /^\/api\/documents\/([^/]+)(?:\/export)?$/.exec(req.path);
    let resourceId = '';
    try { if (documentMatch) resourceId = decodeURIComponent(documentMatch[1]); }
    catch { throw new HttpError(400, 'Malformed resource identifier'); }
    const resource = documentMatch ? db.prepare('SELECT * FROM documents WHERE id=?').get(resourceId) : null;
    res.locals.resource = resource;
    await snapshot.module.createSafeAPIMiddleware({
      getIdentity: () => identity, getResource: () => resource,
      onAudit: (decision: any) => { res.locals.decision = decision; },
      onDenied: (_req: Request, response: Response) => response.status(403).json({ error: 'Forbidden', requestId: res.locals.requestId })
    })(req, res, () => {
      const safe = (req as any).safeapi;
      res.locals.ctx = safe.ctx;
      res.locals.decision = safe.decision;
      for (const endpoint of snapshot.ir.endpoints) {
        if (!endpoint.hasRateLimit || !matches(endpoint.route, req.path)) continue;
        const unit = String(endpoint.rateLimit.unit).toUpperCase();
        const window = unit === 'SECOND' ? 1000 : unit === 'HOUR' ? 3600000 : 60000;
        if (limited(`${snapshot.id}:${identity.userId}:${endpoint.route}`, endpoint.rateLimit.rate, window)) {
          res.setHeader('Retry-After', String(window / 1000));
          return next(new HttpError(429, 'Policy rate limit exceeded'));
        }
      }
      next();
    });
  }));
  function fields(res: Response, resource: any, route: string, requested?: string[]) {
    const snapshot: Snapshot = res.locals.snapshot;
    const decisions = snapshot.module.safeapi_authorizeFields({ ...res.locals.ctx, method: 'GET', path: route, resource }, requested || Object.keys(resource));
    if (requested && decisions.some((d: any) => !d.allowed)) throw new HttpError(403, 'Requested fields are restricted');
    return Object.fromEntries(decisions.filter((d: any) => d.allowed).map((d: any) => [d.field, resource[d.field]]));
  }
  function requested(req: Request) {
    if (req.query.fields === undefined) return undefined;
    if (typeof req.query.fields !== 'string' || !/^[a-zA-Z][a-zA-Z0-9]*(,[a-zA-Z][a-zA-Z0-9]*)*$/.test(req.query.fields)) throw new HttpError(400, 'Invalid fields parameter');
    return req.query.fields.split(',');
  }
  function document(res: Response) { if (!res.locals.resource) throw new HttpError(404, 'Document not found'); return res.locals.resource; }
  function listDocuments(req: Request, res: Response) {
    const snapshot: Snapshot = res.locals.snapshot;
    const docs = db.prepare('SELECT * FROM documents ORDER BY id').all().filter(doc => snapshot.module.safeapi_authorize({ ...res.locals.ctx, method: 'GET', path: `/api/documents/${doc.id}`, resource: doc }).allowed);
    res.json({ documents: docs.map(doc => fields(res, doc, `/api/documents/${doc.id}`, requested(req))) });
  }
  app.get('/api/profile', (_req, res) => res.json(res.locals.identity));
  app.get('/api/documents', listDocuments);
  app.get('/api/documents/:id', (req, res) => res.json(fields(res, document(res), req.path, requested(req))));
  app.get('/api/documents/:id/export', (req, res) => {
    res.setHeader('Content-Disposition', 'attachment; filename="document.json"');
    res.json(fields(res, document(res), req.path, requested(req)));
  });
  app.patch('/api/documents/:id', (req, res) => {
    const doc = document(res);
    if (!req.body || typeof req.body !== 'object' || Array.isArray(req.body) || !Object.keys(req.body).length) throw new HttpError(400, 'Non-empty object required');
    const keys = Object.keys(req.body), snapshot: Snapshot = res.locals.snapshot;
    if (keys.some(key => ['id', 'ownerId'].includes(key))) throw new HttpError(403, 'Identity and ownership fields are immutable');
    if (snapshot.module.safeapi_authorizeFields(res.locals.ctx, keys).some((d: any) => !d.allowed)) throw new HttpError(403, 'Write fields are restricted');
    if (keys.some(key => !['title', 'content', 'secret'].includes(key) || typeof req.body[key] !== 'string' || req.body[key].length > 10000)) throw new HttpError(400, 'Invalid document fields');
    const update = { ...doc, ...req.body };
    db.prepare('UPDATE documents SET title=?,content=?,secret=? WHERE id=?').run(update.title, update.content, update.secret, doc.id);
    res.json(fields(res, update, req.path));
  });
  app.delete('/api/documents/:id', (_req, res) => { const doc = document(res); db.prepare('DELETE FROM documents WHERE id=?').run(doc.id); res.status(204).end(); });
  app.get('/api/admin/documents', listDocuments);
  app.get('/api/admin/audit', (_req, res) => res.json({ events: db.prepare('SELECT * FROM audit_events ORDER BY id DESC LIMIT 200').all() }));
  app.get('/api/admin/traces', (_req, res) => res.json({ traces: db.prepare('SELECT * FROM traces ORDER BY rowid DESC LIMIT 200').all() }));
  app.get('/api/trace/:id', (req, res) => {
    const trace = db.prepare('SELECT * FROM traces WHERE request_id=? AND principal=?').get(req.params.id, res.locals.identity.userId);
    if (!trace) throw new HttpError(404, 'Trace not found');
    res.json(trace);
  });
  app.get('/api/admin/policy', (_req, res) => res.json(policies.status()));
  app.get('/api/admin/templates', (_req, res) => {
    const templates = db.prepare('SELECT * FROM rule_templates ORDER BY name').all().map(row => ({ ...row, config: JSON.parse(String(row.config)) }));
    res.json({ templates });
  });
  app.post('/api/admin/templates', (req, res) => {
    const { name, description = '', config } = req.body || {};
    if (typeof name !== 'string' || !name.trim() || name.length > 80 || typeof description !== 'string' || description.length > 500 || !config || typeof config !== 'object' || Array.isArray(config)) throw new HttpError(400, 'Enter a template name and valid rules');
    const roleList = (roles: any) => Array.isArray(roles) && roles.length > 0 && roles.length <= 30 && roles.every((r: any) => typeof r === 'string' && /^[a-zA-Z][a-zA-Z0-9_]*$/.test(r));
    if (typeof config.auth !== 'boolean' || !Number.isInteger(config.rate) || config.rate < 0 || config.rate > 100000 || !['SECOND', 'MINUTE', 'HOUR'].includes(config.unit) || !Array.isArray(config.rules) || config.rules.length > 100 || !Array.isArray(config.fields) || config.fields.length > 100) throw new HttpError(400, 'Invalid template settings');
    for (const rule of config.rules) if (!rule || !['ALLOW', 'DENY'].includes(rule.effect) || !['GET','POST','PUT','PATCH','DELETE','HEAD','OPTIONS','*'].includes(rule.method) || !roleList(rule.roles) || typeof rule.owner !== 'boolean') throw new HttpError(400, 'Invalid access rule');
    for (const field of config.fields) if (!field || !['ALLOW','DENY'].includes(field.effect) || !roleList(field.roles) || typeof field.names !== 'string' || !/^[a-zA-Z][a-zA-Z0-9_]*(\s*,\s*[a-zA-Z][a-zA-Z0-9_]*)*$/.test(field.names)) throw new HttpError(400, 'Invalid field rule');
    const id = req.body.id || randomUUID();
    if (typeof id !== 'string' || id.length > 100) throw new HttpError(400, 'Invalid template ID');
    if (req.body.id) {
      if (!db.prepare('UPDATE rule_templates SET name=?,description=?,config=?,updated=? WHERE id=?').run(name.trim(), description.trim(), JSON.stringify(config), new Date().toISOString(), id).changes) throw new HttpError(404, 'Template not found');
    } else db.prepare('INSERT INTO rule_templates VALUES (?,?,?,?,?)').run(id, name.trim(), description.trim(), JSON.stringify(config), new Date().toISOString());
    policies.audit(req.body.id ? 'template.update' : 'template.create', res.locals.identity.userId, null, name.trim());
    res.status(201).json({ id });
  });
  app.get('/api/admin/builds/:id', (req, res) => { try { res.json(policies.inspect(String(req.params.id))); } catch (error: any) { throw new HttpError(409, policyError(error)); } });
  app.post('/api/admin/simulate', (req, res) => {
    const {buildId,route,expectations} = req.body || {};
    if (typeof buildId !== 'string' || typeof route !== 'string' || !expectations || ['anonymous','guestWrites','ownership'].some(k=>typeof expectations[k] !== 'boolean') || !['anonymous','guestWrites','ownership'].some(k=>expectations[k])) throw new HttpError(400,'Choose a valid build, route and at least one protection');
    try { res.json(simulate(policies.load(buildId),route,expectations)); }
    catch { throw new HttpError(409,'Simulation requires an intact compiled build and a declared API route'); }
  });
  app.get('/api/admin/builds/:id/stages', async (req, res, next) => {
    try { res.json(await policies.inspectFrontend(String(req.params.id))); }
    catch { next(new HttpError(409, 'Compiler inspection is unavailable. Check that the compiler is rebuilt and the saved build source is intact.')); }
  });
  app.post('/api/admin/compile', asyncRoute(async (req, res) => {
    if (typeof req.body?.source !== 'string' || !req.body.source.trim() || req.body.source.length > 100000) throw new HttpError(400, 'Policy source is required (maximum 100 KB)');
    const result = await policies.compile(req.body.source, res.locals.identity.userId);
    res.status(result.ok ? 201 : 422).json(result);
  }));
  app.post('/api/admin/policy/reload', (req, res) => {
    if (typeof req.body?.buildId !== 'string') throw new HttpError(400, 'buildId required');
    try { res.json(policies.activate(req.body.buildId, res.locals.identity.userId)); }
    catch (error: any) { policies.audit('policy.rejected', res.locals.identity.userId, null); throw new HttpError(409, policyError(error)); }
  });
  app.post('/api/admin/policy/rollback', (_req, res) => {
    try { res.json(policies.rollback(res.locals.identity.userId)); }
    catch (error: any) { throw new HttpError(409, policyError(error)); }
  });
  app.use((_req, _res, next) => next(new HttpError(404, 'Endpoint not found')));
  app.use((error: any, _req: Request, res: Response, _next: NextFunction) => {
    const status = error instanceof HttpError ? error.status : error.type === 'entity.parse.failed' ? 400 : error.type === 'entity.too.large' ? 413 : 500;
    const reason = error instanceof HttpError ? error.message : status === 400 ? 'Malformed JSON' : status === 413 ? 'Request too large' : 'Internal request failure';
    res.locals.reason = reason;
    res.status(status).json({ error: reason, requestId: res.locals.requestId });
  });
  return { app, db, policies, close: () => db.close() };
}
