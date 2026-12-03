export interface AccessRule { effect: 'ALLOW' | 'DENY'; method: string; roles: string[]; owner: boolean }
export interface FieldRule { effect: 'ALLOW' | 'DENY'; names: string; roles: string[] }
export interface RuleConfig { auth: boolean; rate: number; unit: string; rules: AccessRule[]; fields: FieldRule[] }
export interface RuleTemplate { id: string; name: string; description: string; config: RuleConfig; builtin?: boolean }
export const methods = ['GET', 'POST', 'PUT', 'PATCH', 'DELETE', 'HEAD', 'OPTIONS', '*'];
export const methodNames: Record<string, string> = { GET: 'Read', POST: 'Create', PUT: 'Replace', PATCH: 'Update', DELETE: 'Delete', HEAD: 'Read headers', OPTIONS: 'Check options', '*': 'All actions' };
export const freshConfig = (): RuleConfig => ({ auth: true, rate: 60, unit: 'MINUTE', rules: [{ effect: 'ALLOW', method: 'GET', roles: ['user'], owner: false }], fields: [] });
export const builtins: RuleTemplate[] = [
  { id: 'read', name: 'Members can read', description: 'Signed-in members can read. Other actions are denied.', builtin: true, config: freshConfig() },
  { id: 'owner', name: 'Personal documents', description: 'Members read and update their own documents. Administrators can manage all documents.', builtin: true, config: { ...freshConfig(), rules: [ { effect: 'ALLOW', method: 'GET', roles: ['user'], owner: true }, { effect: 'ALLOW', method: 'PATCH', roles: ['user'], owner: true }, { effect: 'ALLOW', method: '*', roles: ['admin'], owner: false } ], fields: [{ effect: 'ALLOW', names: 'id, title, content', roles: ['user'] }, { effect: 'ALLOW', names: 'id, title, content, secret', roles: ['admin'] }, { effect: 'DENY', names: 'ownerId', roles: ['user'] }] } },
  { id: 'admin', name: 'Administrators only', description: 'Only administrators can access this route.', builtin: true, config: { ...freshConfig(), rules: [{ effect: 'ALLOW', method: '*', roles: ['admin'], owner: false }] } },
  { id: 'guest', name: 'Demo guests can read', description: 'Guest accounts can read after signing in. This local server requires a session for protected API routes.', builtin: true, config: { ...freshConfig(), rules: [{ effect: 'ALLOW', method: 'GET', roles: ['guest', 'user'], owner: false }] } }
];
export const copyConfig = (config: RuleConfig): RuleConfig => JSON.parse(JSON.stringify(config));
export const rolesIn = (source: string) => [...new Set([...source.matchAll(/^ROLE\s+(\w+)/gm)].map(m => m[1]))];
export const routesIn = (source: string) => [...new Set([...source.matchAll(/^\s*API\s+(\/\S+)/gm)].map(m => m[1]).concat([...source.matchAll(/^\s*(?:ALLOW|DENY)\s+(?:GET|POST|PUT|PATCH|DELETE|HEAD|OPTIONS|\*)\s+(\/\S+)/gm)].map(m => m[1])))];
const escape = (text: string) => text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
function statements(route: string) {
  const p = escape(route);
  const block = new RegExp(`^\\s*API[ \\t]+${p}[ \\t]*\\{[^}]*\\}`, 'gm');
  const access = new RegExp(`^[ \\t]*(?:ALLOW|DENY)[ \\t]+(?:GET|POST|PUT|PATCH|DELETE|HEAD|OPTIONS|\\*)[ \\t]+${p}(?=[ \\t])[^\\r\\n]*`, 'gm');
  const fields = new RegExp(`^[ \\t]*(?:ALLOW|DENY)[ \\t]+FIELD[^\\r\\n]*[ \\t]+ON[ \\t]+${p}(?=[ \\t])[^\\r\\n]*`, 'gm');
  return { block, access, fields };
}
export function readRoute(source: string, route: string): RuleConfig {
  const patterns = statements(route);
  const blocks = source.match(patterns.block) || [];
  if (blocks.length > 1) throw new Error('This route has several API blocks. Edit its source in Compiler to merge them first.');
  const body = (blocks[0] || '').split('{')[1]?.split('}')[0] || '';
  const remainder = body.replace(/\/\/[^\n]*/g, '').replace(/REQUIRE\s+AUTHENTICATION/g, '').replace(/RATE_LIMIT\s+\d+\s+PER\s+(SECOND|MINUTE|HOUR)/g, '').trim();
  if (remainder) throw new Error('This route has advanced settings. Edit them in Compiler → Policy source; the form will not overwrite them.');
  const rate = body.match(/RATE_LIMIT\s+(\d+)\s+PER\s+(\w+)/);
  const config: RuleConfig = { auth: /REQUIRE\s+AUTHENTICATION/.test(body), rate: rate ? Number(rate[1]) : 0, unit: rate?.[2] || 'MINUTE', rules: [], fields: [] };
  for (const line of source.match(patterns.access) || []) {
    const match = line.trim().match(/^(ALLOW|DENY)\s+(\S+)\s+\S+\s+ROLE\s+([\w, ]+?)(?:\s+IF\s+(.+))?$/);
    if (!match || (match[4] && match[4].trim() !== 'resource.ownerId == request.user.id')) throw new Error('This route uses a custom condition. Edit it in Compiler → Policy source.');
    config.rules.push({ effect: match[1] as AccessRule['effect'], method: match[2], roles: match[3].split(',').map(s => s.trim()), owner: !!match[4] });
  }
  for (const line of source.match(patterns.fields) || []) {
    const match = line.trim().match(/^(ALLOW|DENY)\s+FIELD\s+([\w, ]+)\s+ON\s+\S+\s+FOR\s+ROLE\s+([\w, ]+)$/);
    if (!match) throw new Error('This route has advanced field rules. Edit them in Compiler → Policy source.');
    config.fields.push({ effect: match[1] as FieldRule['effect'], names: match[2].trim(), roles: match[3].split(',').map(s => s.trim()) });
  }
  return config;
}
export function validateConfig(config: RuleConfig, roles: string[]) {
  if (!Number.isInteger(config.rate) || config.rate < 0 || config.rate > 100000) throw new Error('Request limit must be a whole number between 0 and 100,000.');
  for (const rule of [...config.rules, ...config.fields]) if (!rule.roles.length || rule.roles.some(role => !roles.includes(role))) throw new Error('Select at least one available role for every rule.');
  for (const rule of config.fields) if (!/^[a-zA-Z][a-zA-Z0-9_]*(\s*,\s*[a-zA-Z][a-zA-Z0-9_]*)*$/.test(rule.names)) throw new Error('Enter field names separated by commas, such as title, content.');
}
export function writeRoute(source: string, route: string, config: RuleConfig) {
  if (!/^\/(?:[A-Za-z0-9_:-]+\/)*[A-Za-z0-9_:*-]+$/.test(route)) throw new Error('Use a route such as /api/documents/:id, without spaces or a full website address.');
  if (route.startsWith('/api/admin') || route === '/*' || route === '/api/*') throw new Error('Dashboard management routes are reserved. Choose a more specific API route.');
  validateConfig(config, rolesIn(source));
  if (routesIn(source).includes(route)) readRoute(source, route);
  const patterns = statements(route);
  const rest = source.replace(patterns.block, '').replace(patterns.access, '').replace(patterns.fields, '').trim();
  const block = [`API ${route} {`, ...(config.auth ? ['  REQUIRE AUTHENTICATION'] : []), ...(config.rate ? [`  RATE_LIMIT ${config.rate} PER ${config.unit}`] : []), '}'];
  const access = config.rules.map(r => `${r.effect} ${r.method} ${route} ROLE ${r.roles.join(', ')}${r.owner ? ' IF resource.ownerId == request.user.id' : ''}`);
  const fields = config.fields.map(r => `${r.effect} FIELD ${r.names} ON ${route} FOR ROLE ${r.roles.join(', ')}`);
  return [rest, '', ...block, ...access, ...fields, ''].join('\n');
}

export function deleteRoute(source: string, route: string) {
  if (route.startsWith('/api/admin') || route === '/*' || route === '/api/*') throw new Error('Dashboard management routes cannot be deleted here.');
  if (!routesIn(source).includes(route)) throw new Error('This API is no longer in the draft.');
  // Use the same supported-source boundary as the rule editor.
  readRoute(source, route);
  const patterns = statements(route);
  return source.replace(patterns.block, '').replace(patterns.access, '').replace(patterns.fields, '').trim() + '\n';
}


