export interface Reply<T = unknown> { status: number; data: T; requestId: string | null }
export interface Session { token: string; username: string; role: string; expires: number }
export interface PolicyStatus { active: string; previous: string | null; version: string; latest: { id: string; status: string; diagnostics: string } | null }
export interface Finding { code: string; severity: string; title: string; explanation: string; remediation: string; line: number; col: number; definite: boolean }
export interface Graph { nodes: { id: number; kind: string; name: string; label: string }[]; edges: { from: number; to: number; kind: string; label: string }[] }
export interface Build { id: string; status: string; source: string; diagnostics: string; artifacts: Record<string, unknown> }
export interface Trace { request_id: string; principal: string; endpoint: string; method: string; allowed: number; reason: string; policy_version: string; rule_id: number; source: string; status: number }
export async function request<T>(route: string, token = '', method = 'GET', body?: unknown): Promise<Reply<T>> {
  // The playground is intentionally limited to this application's API.
  if (!route.startsWith('/api/') || route.includes('\\') || route.includes('#')) throw new Error('Use an /api/ endpoint on this server');
  const response = await fetch(route, { method, headers: { ...(token ? { Authorization: `Bearer ${token}` } : {}), ...(body !== undefined ? { 'Content-Type': 'application/json' } : {}) }, body: body === undefined ? undefined : JSON.stringify(body) });
  const text = await response.text();
  let data: unknown;
  try { data = text ? JSON.parse(text) : null; } catch { data = { error: text }; }
  return { status: response.status, data: data as T, requestId: response.headers.get('x-request-id') };
}
export async function checked<T>(route: string, token = '', method = 'GET', body?: unknown): Promise<T> {
  const reply = await request<T & { error?: string }>(route, token, method, body);
  if (reply.status >= 400) throw new Error(reply.data?.error || `HTTP ${reply.status}`);
  return reply.data;
}
