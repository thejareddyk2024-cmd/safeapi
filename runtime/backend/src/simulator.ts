import { Snapshot } from './policy';
export interface Expectations { anonymous: boolean; guestWrites: boolean; ownership: boolean }
export function simulate(snapshot: Snapshot, route: string, expectations: Expectations) {
  if (!snapshot.ir.endpoints.some((e: any) => e.route === route)) throw new Error('Choose a declared API route');
  if (expectations.ownership && !route.split('/').some(part => part.startsWith(':'))) throw new Error('Ownership checks require an API route with a resource parameter, such as /api/documents/:id');
  const path = route.split('/').map(p => p === '*' ? 'sample' : p.startsWith(':') ? 'sample-document' : p).join('/');
  const params = Object.fromEntries(route.split('/').filter(p => p.startsWith(':')).map(p => [p.slice(1), 'sample-document']));
  const results: any[] = [];
  function run(category: string, role: string, authenticated: boolean, method: string, ownerId: string, expectation: string) {
    const context = {method, path, role, authenticated, userId: authenticated ? 'alice' : '', params, resource: {id:'sample-document',ownerId,title:'Sample',content:'Sample',secret:'Synthetic secret'}};
    const decision = snapshot.module.safeapi_authorize(context);
    results.push({category, role: authenticated ? role : 'Anonymous', method, path, owner: ownerId, expectation, allowed:!!decision.allowed, violation:!!decision.allowed, reason:decision.reason, ruleId:decision.ruleId || null, source:decision.src || null});
  }
  if (expectations.anonymous) for (const method of ['GET','POST','PUT','PATCH','DELETE']) run('Authentication bypass', '', false, method, 'alice', 'Anonymous requests must be blocked');
  if (expectations.guestWrites) for (const method of ['POST','PUT','PATCH','DELETE']) run('Guest method escalation', 'guest', true, method, 'alice', 'Guests must not create, change or delete resources');
  if (expectations.ownership) for (const method of ['GET','PATCH','DELETE']) run('Cross-owner access', 'user', true, method, 'bob', 'Users must not read, modify or delete another owner’s resource');
  return {buildId:snapshot.id, version:snapshot.version, route, expectations, total:results.length, violations:results.filter(r=>r.violation).length, results,
    scope:'Synthetic authorization decisions only. No HTTP requests or database changes are performed. Field filtering, rate limits, endpoint behavior and all possible inputs are outside this run.'};
}
