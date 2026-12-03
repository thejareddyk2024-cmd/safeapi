import { useEffect, useState } from 'react';
import { Build, checked, Finding, Graph, PolicyStatus, Reply, request, Session, Trace } from './api';
import { GraphView } from './GraphView';
import { RuleForm } from './RuleForm';
import { CompilerStages } from './CompilerStages';
import { builtins, copyConfig, deleteRoute, freshConfig, methodNames, readRoute, rolesIn, routesIn, RuleTemplate, validateConfig, writeRoute } from './rules';
import { AttackSimulator } from './AttackSimulator';
import './App.css';
import './Theme.css';
const pages = ['APIs & rules', 'Templates', 'Try a request', 'Compiler', 'Compiler stages', 'Attack simulator', 'Login'];
const subtitles = ['Choose an API. Set permissions. Put your rules to work.', 'Start with a preset, or create a reusable set of rules.', 'See what your active rules allow and block.', 'Follow your rules from policy language to executable middleware.', 'Explore tokens, parsing decisions and intermediate compiler output.', 'Probe policy decisions against your security expectations.', 'Sign in once and manage your workspace session.'];
const words = (key: string) => key.replace(/([a-z])([A-Z])/g, '$1 $2').replace(/_/g, ' ');
function Readable({ value, depth = 0 }: { value: unknown; depth?: number }) {
  if (value === undefined || value === null) return <span className="muted">Not available</span>;
  if (typeof value !== 'object') return <span>{typeof value === 'boolean' ? value ? 'Yes' : 'No' : String(value)}</span>;
  if (!Object.keys(value).length) return <span className="muted">No fields returned</span>;
  if (depth > 6) return <span>Additional nested details</span>;
  if (Array.isArray(value)) return value.length ? <div className="readable-list">{value.map((item, i) => <div key={i}><Readable value={item} depth={depth + 1} /></div>)}</div> : <span className="muted">None</span>;
  return <dl className="readable">{Object.entries(value).map(([key, item]) => <div key={key}><dt>{words(key)}</dt><dd><Readable value={item} depth={depth + 1} /></dd></div>)}</dl>;
}
interface IR { roles?: { name: string; extends?: string[] }[]; endpoints?: unknown[]; rules?: unknown[] }
interface Verification { verification_results: { status: string; property: string; inputs_explored: number; notes: string; counterexamples: unknown[] }[] }
export default function App() {
  const [page, setPage] = useState('Login');
  const [restoring, setRestoring] = useState(true);
  const [demoSessions, setDemoSessions] = useState<Record<string, Session>>({});
  const [session, setSession] = useState<Session | null>(null);
  const [username, setUsername] = useState('admin'), [password, setPassword] = useState('admin-demo');
  const [status, setStatus] = useState<PolicyStatus | null>(null), [build, setBuild] = useState<Build | null>(null);
  const [source, setSource] = useState(''), [activeSource, setActiveSource] = useState('');
  const [busy, setBusy] = useState(false), [error, setError] = useState(''), [notice, setNotice] = useState('');
  const [health, setHealth] = useState('Connecting');
  const [templates, setTemplates] = useState<RuleTemplate[]>([]);
  const [route, setRoute] = useState('/api/documents/:id'), [editing, setEditing] = useState<string | null>(null);
  const [formOpen, setFormOpen] = useState(false), [config, setConfig] = useState(freshConfig());
  const [selectedTemplate, setSelectedTemplate] = useState('read');
  const [templateName, setTemplateName] = useState(''), [templateDescription, setTemplateDescription] = useState('');
  const [templateEditing, setTemplateEditing] = useState<string | null>(null);
  const [templateConfig, setTemplateConfig] = useState(freshConfig());
  const [roleName, setRoleName] = useState('');
  const [deletedDraft, setDeletedDraft] = useState<{before:string;after:string;route:string}|null>(null);
  const [identity, setIdentity] = useState('alice'), [demoPassword, setDemoPassword] = useState('alice-demo');
  const [method, setMethod] = useState('GET'), [endpoint, setEndpoint] = useState('/api/documents/alice-private');
  const [payload, setPayload] = useState([{ name: 'title', value: 'Updated document' }]);
  const [response, setResponse] = useState<Reply | null>(null), [traces, setTraces] = useState<Trace[]>([]);
  const token = session?.token || '';
  const allTemplates = [...builtins, ...templates];
  const roles = rolesIn(source), routes = routesIn(source), dirty = source !== activeSource;
  const checkedCurrent = build?.status === 'valid' && build.source === source;
  const findings = (build?.artifacts['policy.analysis.json'] as { findings: Finding[] } | undefined)?.findings || [];
  const ir = build?.artifacts['policy.ir.json'] as IR | undefined;
  const originalIR = build?.artifacts['policy.original-ir.json'] as IR | undefined;
  const verification = build?.artifacts['policy.verification.json'] as Verification | undefined;
  const currentTrace = traces.find(t => t.request_id === response?.requestId);
  async function work(action: () => Promise<void> | void) { setBusy(true); setError(''); setNotice(''); try { await action(); } catch (e) { setError(e instanceof Error ? e.message : 'Request failed'); } finally { setBusy(false); } }
  useEffect(() => { checked<{ status: string }>('/api/health').then(h => setHealth(h.status === 'ok' ? 'Running' : 'Unavailable')).catch(() => setHealth('Offline')); }, []);
  useEffect(() => {
    let live = true;
    async function restore() {
      try {
        const saved = JSON.parse(sessionStorage.getItem('safeapi.workspace') || 'null') as Session | null;
        if (saved?.token && saved.expires > Date.now()) {
          await loadActive(saved.token); await fetchTemplates(saved.token);
          if (live) { setSession(saved); setPage(pages[0]); }
        } else sessionStorage.removeItem('safeapi.workspace');
      } catch { sessionStorage.removeItem('safeapi.workspace'); }
      finally { if (live) setRestoring(false); }
    }
    restore();
    return () => { live = false; };
  }, []);
  useEffect(() => {
    if (!session) return;
    const timer = window.setTimeout(() => { signOut(); setError('Your session expired. Sign in again here.'); }, Math.max(0, session.expires - Date.now()));
    return () => window.clearTimeout(timer);
  }, [session]);
  function signOut() {
    sessionStorage.removeItem('safeapi.workspace'); setSession(null); setDemoSessions({}); setSource(''); setActiveSource(''); setBuild(null); setStatus(null); setTemplates([]); setTraces([]); setResponse(null); setFormOpen(false); setDeletedDraft(null); setPage('Login'); setNotice('');
  }
  async function signInDemo() {
    const account = await checked<Session>('/api/auth/login', '', 'POST', {username:identity,password:demoPassword});
    setDemoSessions(previous => ({...previous,[identity]:account})); setNotice(`${identity} is ready for requests. Open Try a request.`);
  }
  async function fetchTemplates(auth = token) { setTemplates((await checked<{ templates: RuleTemplate[] }>('/api/admin/templates', auth)).templates); }
  async function loadActive(auth = token) {
    const current = await checked<PolicyStatus>('/api/admin/policy', auth);
    const active = await checked<Build>(`/api/admin/builds/${current.active}`, auth);
    setStatus(current); setBuild(active); setActiveSource(active.source); setSource(active.source); setFormOpen(false);
  }
  async function signIn() {
    const authenticated = await checked<Session>('/api/auth/login', '', 'POST', { username, password });
    await loadActive(authenticated.token); await fetchTemplates(authenticated.token); setSession(authenticated); sessionStorage.setItem('safeapi.workspace', JSON.stringify(authenticated)); setPage(pages[0]);
  }
  async function compile(text = source) {
    const result = await request<{ ok: boolean; id: string; diagnostics: string; error?: string }>('/api/admin/compile', token, 'POST', { source: text });
    if (![201, 422].includes(result.status)) throw new Error(result.data.error || 'Unable to check rules');
    const candidate = await checked<Build>(`/api/admin/builds/${result.data.id}`, token);
    setBuild(candidate); setStatus(await checked('/api/admin/policy', token));
    if (!result.data.ok) { setPage('Compiler'); throw new Error('The compiler found an error. Review the diagnostics below; your running rules are unchanged.'); }
    setNotice('Rules checked successfully. Review compiler findings before enabling them.');
    return candidate;
  }
  async function activate(candidate: Build) {
    const next = await checked<PolicyStatus>('/api/admin/policy/reload', token, 'POST', { buildId: candidate.id });
    setStatus(next); setActiveSource(candidate.source); setNotice('Your rules are now running. Try a request to see the result.');
  }
  async function saveRoute(enable: boolean) {
    if (!editing && routes.includes(route.trim())) throw new Error('This API already has rules. Choose Edit rules on its card.');
    const next = writeRoute(source, route.trim(), config);
    setSource(next); setFormOpen(false);
    if (enable) await activate(await compile(next)); else setNotice('API rules saved to your draft. Check and enable the draft when ready.');
  }
  function useTemplate(template: RuleTemplate) { setConfig(copyConfig(template.config)); setSelectedTemplate(template.id); setEditing(null); setRoute('/api/new-endpoint'); setPage('APIs & rules'); setFormOpen(true); }
  async function saveTemplate() {
    validateConfig(templateConfig, roles);
    if (!templateName.trim()) throw new Error('Give your template a name.');
    await checked('/api/admin/templates', token, 'POST', { id: templateEditing || undefined, name: templateName, description: templateDescription, config: templateConfig });
    await fetchTemplates(); setTemplateEditing(null); setTemplateName(''); setTemplateDescription(''); setNotice('Template saved in your project database.');
  }
  async function send() {
    setResponse(null);
    const account = identity === session?.username ? session : demoSessions[identity];
    if (identity !== 'anonymous' && (!account || account.expires <= Date.now())) { setPage('Login'); throw new Error(`Sign in as ${identity} under Request demo account, then return to Try a request.`); }
    const auth = identity === 'anonymous' ? '' : account!.token;
    if (['POST', 'PATCH', 'PUT'].includes(method) && payload.some(p => !/^[a-zA-Z][a-zA-Z0-9_]*$/.test(p.name))) throw new Error('Each request field needs a valid name.');
    const result = await request(endpoint, auth, method, ['POST', 'PATCH', 'PUT'].includes(method) ? Object.fromEntries(payload.map(p => [p.name, p.value])) : undefined);
    setResponse(result); setTraces((await checked<{ traces: Trace[] }>('/api/admin/traces', token)).traces);
  }
  function apiCard(apiRoute: string) {
    let summary; try { summary = readRoute(source, apiRoute); } catch { summary = null; }
    const reserved = apiRoute.startsWith('/api/admin');
    return <article className="api-card" key={apiRoute}><div className="section-top"><h3>{apiRoute}</h3><span className="pill">{reserved ? 'Dashboard access' : dirty ? 'Draft view' : 'Running'}</span></div><p>{summary?.auth ? 'Sign-in required' : summary ? 'No policy sign-in requirement' : 'Advanced policy'}{summary?.rate ? ` · ${summary.rate} requests per ${summary.unit.toLowerCase()}` : ''}</p>
      {summary && <ul className="rule-summary">{summary.rules.map((r, i) => <li key={i}><strong>{r.effect === 'ALLOW' ? 'Allow' : 'Block'} {methodNames[r.method]?.toLowerCase() || r.method}</strong> for {r.roles.join(', ')}{r.owner ? ' · own resources only' : ''}</li>)}</ul>}
      {reserved ? <small>Management access stays protected when you enable a policy.</small> : <div className="actions"><button onClick={() => work(() => { setConfig(readRoute(source, apiRoute)); setSelectedTemplate(''); setEditing(apiRoute); setRoute(apiRoute); setFormOpen(true); })}>Edit rules</button><button className="danger" onClick={() => work(() => { const next = deleteRoute(source, apiRoute); setDeletedDraft({before:source,after:next,route:apiRoute}); setSource(next); if (editing === apiRoute) setFormOpen(false); setNotice('API and its direct rules removed from the draft. Check and enable to apply. The backend endpoint still exists; broader matching rules may still allow access.'); })}>Delete API</button></div>}</article>;
  }
  return <div className="shell"><aside><div className="brand"><span className="mark">S</span><div>SafeAPI<small>RULES THAT RUN</small></div></div><div className="nav-label">YOUR WORKSPACE</div><nav aria-label="Workspace">{pages.map((name, i) => <button key={name} className={page === name ? 'selected' : ''} onClick={() => { setPage(name); setError(''); }}><span>0{i + 1}</span>{name}</button>)}</nav><div className="sidebar-note"><span className="dot" />{health}<br /><small>Policy compiler · Local demo</small></div></aside>
    <div className="main"><header><span>Workspace / <strong>{page}</strong></span><div className="header-status"><span className="pill good">{status ? `Active version ${status.version}` : health}</span>{<button onClick={() => setPage('Login')}>{session ? `Account: ${session.username}` : 'Login'}</button>}</div></header><main><div className="eyebrow">SECURE YOUR API</div><h1>{page}</h1><p className="subtitle">{subtitles[pages.indexOf(page)]}</p>
    {!session && !restoring && page === 'Login' && <section className="panel login"><h2>Open your workspace</h2><p>Sign in to manage API rules and templates.</p><div className="form-row"><label>Username<input value={username} onChange={e => setUsername(e.target.value)} autoComplete="username" /></label><label>Password<input type="password" value={password} onChange={e => setPassword(e.target.value)} autoComplete="current-password" /></label><button className="primary" disabled={busy} onClick={() => work(signIn)}>Sign in</button></div><small>Local demo: admin / admin-demo</small></section>}
    {restoring && <p role="status">Restoring your session…</p>}
    {!session && !restoring && page !== 'Login' && <section className="panel"><p>Sign in from the Login tab to access your workspace.</p><button className="primary" onClick={() => setPage('Login')}>Go to Login</button></section>}
    {session && page === 'Login' && <><section className="panel"><h2>Workspace account</h2><p>Signed in as {session.username} · {session.role}</p><p>Your session is reused across pages and refreshes in this browser tab until it expires.</p><button onClick={signOut}>Sign out</button><button onClick={() => setPage(pages[0])}>Open workspace</button></section><section className="panel"><h2>Request demo account</h2><p>Sign in here as a sample user to exercise their permissions in Try a request. This does not change your workspace account.</p><div className="form-row"><label>Demo account<select value={identity} onChange={e => {setIdentity(e.target.value);setDemoPassword(`${e.target.value}-demo`);}}><option value="anonymous" disabled>Select a demo account</option>{['alice','bob','guest','manager','admin'].map(u=><option key={u}>{u}</option>)}</select></label><label>Demo password<input type="password" value={demoPassword} onChange={e=>setDemoPassword(e.target.value)} /></label><button disabled={busy || identity === 'anonymous'} onClick={() => work(signInDemo)}>Sign in demo account</button></div><p>Ready accounts: {[session.username,...Object.keys(demoSessions).filter(u=>demoSessions[u].expires>Date.now() && u!==session.username)].join(', ')}. Anonymous requests require no login.</p></section></>}
    {busy && <p role="status" className="notice">Working…</p>}{error && <p role="alert" className="error">{error}</p>}{notice && <p role="status" className="notice">{notice}</p>}
    {session && <fieldset className="workspace" disabled={busy}>
    {page === 'Attack simulator' && <AttackSimulator build={build} token={token} />}
    {page === 'Compiler stages' && <CompilerStages build={build} source={source} token={token} busy={busy} onCompile={() => work(() => compile().then(() => undefined))} />}
    {page === 'APIs & rules' && <>
      {deletedDraft && source === deletedDraft.after && <section className="notice"><p>Removed {deletedDraft.route} from this draft.</p><button onClick={() => { setSource(deletedDraft.before); setDeletedDraft(null); setNotice('Deletion undone in the draft.'); }}>Undo deletion</button></section>}

      <section className="launchbar"><div><strong>{dirty ? 'You have draft changes' : 'Your saved rules are running'}</strong><p>{checkedCurrent ? 'This draft has passed compilation.' : 'Check your changes with the compiler before enabling them.'}</p></div><div className="actions"><button onClick={() => work(() => compile().then(() => undefined))}>Check draft</button><button className="primary" disabled={!checkedCurrent || !dirty} onClick={() => work(() => activate(build!))}>Enable checked rules</button><button onClick={() => work(() => loadActive())}>Load running rules</button></div></section>
      <div className="section-top"><h2>{routes.length} API routes</h2><button className="primary" onClick={() => { setEditing(null); setRoute('/api/new-endpoint'); setConfig(freshConfig()); setSelectedTemplate('read'); setFormOpen(true); }}>+ Add API rules</button></div><p className="hint">Configure access to routes your backend implements. Adding rules does not create a new API endpoint. Unmatched requests are denied.</p>
      {formOpen && <section className="panel"><div className="section-top"><h2>{editing ? 'Edit API rules' : 'Add API rules'}</h2><button onClick={() => setFormOpen(false)}>Cancel</button></div><div className="form-row"><label>API route<input value={route} readOnly={!!editing} onChange={e => setRoute(e.target.value)} placeholder="/api/documents/:id" /></label><label>Start from a template<select value={selectedTemplate} onChange={e => { setSelectedTemplate(e.target.value); const t = allTemplates.find(t => t.id === e.target.value); if (t) setConfig(copyConfig(t.config)); }}><option value="">Custom rules</option>{allTemplates.map(t => <option key={t.id} value={t.id}>{t.name}</option>)}</select></label></div><RuleForm value={config} onChange={next => { setConfig(next); setSelectedTemplate(''); }} roles={roles} /><div className="actions save-actions"><button onClick={() => work(() => saveRoute(false))}>Save to draft</button><button className="primary" onClick={() => work(() => saveRoute(true))}>Check & enable these rules</button><button onClick={() => { setTemplateConfig(copyConfig(config)); setPage('Templates'); setTemplateEditing(null); setTemplateName(''); setTemplateDescription(''); }}>Save these rules as a template</button></div><small>Enabling compiles the entire draft, including any other saved changes.</small></section>}
      <div className="api-grid">{routes.map(apiCard)}</div><details className="panel"><summary>Manage roles</summary><p>Available roles: {roles.join(', ')}. New roles are added to the policy; user accounts must be assigned roles by the backend.</p><div className="form-row"><label>New role name<input value={roleName} onChange={e => setRoleName(e.target.value)} placeholder="reviewer" /></label><button onClick={() => work(() => { if (!/^[a-z][a-z0-9_]*$/.test(roleName) || roles.includes(roleName)) throw new Error('Use a unique lowercase role name with letters, numbers or underscores.'); setSource(source + '\nROLE ' + roleName + '\n'); setRoleName(''); setNotice('Role added to the draft.'); })}>Add role to draft</button></div></details>
      {status?.previous && <details className="panel"><summary>Restore previous rules</summary><p>Restore the previous active build. Policies that block dashboard access are rejected.</p><button onClick={() => work(async () => { await checked('/api/admin/policy/rollback', token, 'POST', {}); await loadActive(); setNotice('Previous rules restored.'); })}>Restore previous version</button></details>}
    </>}
    {page === 'Templates' && <><div className="api-grid">{allTemplates.map(t => <article className="api-card" key={t.id}><span className="pill">{t.builtin ? 'Starter template' : 'Your template'}</span><h2>{t.name}</h2><p>{t.description}</p><p>{t.config.rules.length} access rules · {t.config.fields.length} field rules</p><div className="actions"><button className="primary" onClick={() => useTemplate(t)}>Use for an API</button><button onClick={() => { setTemplateConfig(copyConfig(t.config)); setTemplateEditing(t.builtin ? null : t.id); setTemplateName(t.builtin ? t.name + ' copy' : t.name); setTemplateDescription(t.description); }}>{t.builtin ? 'Customize a copy' : 'Edit template'}</button></div></article>)}</div><section className="panel"><div className="section-top"><h2>{templateEditing ? 'Edit your template' : 'Create your own template'}</h2><button onClick={() => { setTemplateConfig(freshConfig()); setTemplateEditing(null); setTemplateName(''); setTemplateDescription(''); }}>Start fresh</button></div><p>Saved templates are reusable and stored in this project’s database. Editing a template does not change rules already applied to an API.</p><div className="form-row"><label>Template name<input maxLength={80} value={templateName} onChange={e => setTemplateName(e.target.value)} placeholder="Team documents" /></label><label>Description<input maxLength={500} value={templateDescription} onChange={e => setTemplateDescription(e.target.value)} placeholder="Who should use these rules?" /></label></div><RuleForm value={templateConfig} onChange={setTemplateConfig} roles={roles} /><button className="primary save-actions" onClick={() => work(saveTemplate)}>Save template</button></section></>}
    {page === 'Try a request' && <><section className="panel"><h2>Send a request to the running API</h2><p>Requests use the active policy. Sign in to demo accounts on the Login tab before selecting them here.</p><div className="form-row"><label>Who is making the request?<select value={identity} onChange={e => { setIdentity(e.target.value); setDemoPassword(`${e.target.value}-demo`); }}>{['alice','bob','guest','manager','admin','anonymous'].map(u => <option key={u}>{u}</option>)}</select></label><label>Action<select value={method} onChange={e => setMethod(e.target.value)}>{['GET','PATCH','POST','PUT','DELETE'].map(m => <option key={m} value={m}>{methodNames[m]} ({m})</option>)}</select></label></div><label>Endpoint<input value={endpoint} onChange={e => setEndpoint(e.target.value)} /></label><div className="presets"><button onClick={() => { setEndpoint('/api/documents/alice-private'); setMethod('GET'); }}>Alice’s document</button><button onClick={() => { setEndpoint('/api/documents/bob-private'); setMethod('GET'); }}>Bob’s document</button><button onClick={() => { setEndpoint('/api/admin/documents'); setMethod('GET'); }}>Admin documents</button></div>{['POST','PATCH','PUT'].includes(method) && <><h3>Data to send</h3>{payload.map((p, i) => <div className="form-row" key={i}><label>Field name<input value={p.name} onChange={e => setPayload(payload.map((x,j) => j === i ? {...x,name:e.target.value} : x))} /></label><label>Text value<input value={p.value} onChange={e => setPayload(payload.map((x,j) => j === i ? {...x,value:e.target.value} : x))} /></label><button onClick={() => setPayload(payload.filter((_,j) => j !== i))}>Remove field</button></div>)}<button onClick={() => setPayload([...payload,{name:'content',value:''}])}>+ Add field</button><p>Document updates accept text fields. Owner and document ID cannot be changed.</p></>}<button className="primary" onClick={() => work(send)}>Send request</button></section>
      {response && <div className="two-col"><section className="panel"><h2>{response.status < 400 ? 'Request succeeded' : response.status === 403 ? 'Access blocked' : 'Request unsuccessful'} <span className="pill">HTTP {response.status}</span></h2>{response.status === 204 ? <p>Completed. No response content.</p> : <Readable value={response.data} />}</section><section className="panel"><h2>Why this happened</h2>{currentTrace ? <><p>{currentTrace.reason}</p><p>Account: {currentTrace.principal || 'Anonymous'} · Rule: {currentTrace.rule_id || 'No matching rule'}</p></> : <p>No matching trace available.</p>}</section></div>}
      <section className="panel"><div className="section-top"><h2>Recent decisions</h2><button onClick={() => work(async () => setTraces((await checked<{traces: Trace[]}>('/api/admin/traces', token)).traces))}>Refresh activity</button></div><div className="table-scroll"><table><thead><tr><th>Account</th><th>Request</th><th>Outcome</th><th>Reason</th></tr></thead><tbody>{traces.map(t => <tr key={t.request_id}><td>{t.principal || 'Anonymous'}</td><td>{t.method} {t.endpoint}</td><td>{t.status < 400 ? 'Succeeded' : 'Blocked / failed'} ({t.status})</td><td>{t.reason}</td></tr>)}</tbody></table></div>{!traces.length && <p>Send a request or refresh to load recorded decisions.</p>}</section></>}
    {page === 'Compiler' && <><section className="panel"><div className="section-top"><h2>From rules to enforcement</h2><button className="primary" onClick={() => work(() => compile().then(() => undefined))}>Check current draft</button></div><p>{build ? `Last checked build: ${build.status === 'valid' ? 'compiled successfully' : 'failed'}. ${build.source !== source ? 'The current draft has newer changes.' : 'This matches the current draft.'}` : 'Check your rules to see compiler results.'}</p><div className="pipeline">{[['1','Lexical analysis','Recognizes keywords, routes, roles and values.'],['2','Parsing','Checks the grammar and builds an abstract syntax tree.'],['3','Semantic analysis','Validates roles, references and expression types.'],['4','Intermediate representation','Converts rules into structured, typed policy instructions.'],['5','Analysis & optimization','Analyzes interactions and transforms the policy representation.'],['6','Code generation','Produces JavaScript middleware for API enforcement.']].map(([n,title,detail]) => <article key={n}><span className="step-number">{n}</span><h3>{title}</h3><p>{detail}</p><small>{build?.status === 'valid' ? 'Completed in this build' : 'Results unavailable until compilation succeeds'}</small></article>)}</div><p>The pipeline describes compiler stages; no simulated timings are shown. Bounded verification is performed separately from code generation.</p></section>
      {build?.diagnostics && <section className="panel"><h2>Compiler messages</h2><pre>{build.diagnostics.replace(/\x1b\[[0-9;]*m/g, '')}</pre></section>}
      <section className="panel"><h2>Security findings ({findings.length})</h2>{findings.map((f,i) => <article className="finding" key={i}><span className="pill warn">{f.severity}</span><h3>{f.title}</h3><p>{f.explanation}</p><p><strong>Suggested change:</strong> {f.remediation}</p><small>Line {f.line}, column {f.col} · {f.definite ? 'Definite finding' : 'Heuristic finding'}</small></article>)}{!findings.length && <p>{build?.status === 'valid' ? 'No analyzer findings for this build.' : 'Compile successfully to view findings.'}</p>}</section>
      <section className="panel"><h2>Bounded verification</h2><p>These checks explore a limited set of requests. A check without a counterexample is not a universal proof of security.</p>{verification?.verification_results.map((v,i) => <article className="finding" key={i}><span className="pill">{v.status === 'NoCounterexampleFound' ? 'No counterexample found' : v.status === 'CounterexampleFound' ? 'Example requiring review found' : words(v.status)}</span><h3>{v.property}</h3><p>{v.inputs_explored} inputs explored · {v.notes}</p>{v.counterexamples.length > 0 && <details><summary>Inspect {v.counterexamples.length} examples</summary><Readable value={v.counterexamples} /></details>}</article>) || <p>No verification results available.</p>}</section>
      <section className="panel"><h2>Intermediate representation</h2>{ir ? <><div className="metrics"><section><small>ROLES</small><strong>{ir.roles?.length || 0}</strong></section><section><small>ROUTES</small><strong>{ir.endpoints?.length || 0}</strong></section><section><small>ORIGINAL RULES</small><strong>{originalIR?.rules?.length ?? '—'}</strong></section><section><small>OPTIMIZED RULES</small><strong>{ir.rules?.length ?? '—'}</strong></section></div><p>Optimization may leave the rule count unchanged. The compiler checks transformed IR for structural validity.</p><details><summary>Role inheritance</summary><ul>{ir.roles?.map(r => <li key={r.name}>{r.name}{r.extends?.length ? ` inherits ${r.extends.join(', ')}` : ' is a base role'}</li>)}</ul></details><details><summary>Inspect compiled rules</summary><Readable value={ir.rules} /></details></> : <p>Compile rules to inspect their intermediate representation.</p>}</section>
      <section className="panel"><h2>Policy relationships</h2><GraphView graph={build?.artifacts['policy.graph.json'] as Graph | undefined} /></section><details className="panel"><summary>Advanced: edit policy source</summary><p>The forms generate this SafeAPI language. Editing it changes your draft; check it before enabling. Keep dashboard management permissions.</p><label>Policy source<textarea className="editor" value={source} onChange={e => { setSource(e.target.value); setFormOpen(false); }} spellCheck={false} /></label></details><details className="panel"><summary>Generated JavaScript middleware</summary><p>This executable output comes from the last checked build. Edit the policy source or rule forms to change it.</p>{typeof build?.artifacts['policy.generated.js'] === 'string' ? <pre>{String(build.artifacts['policy.generated.js'])}</pre> : <p>No generated code available.</p>}</details>
    </>}
    </fieldset>}
    </main><footer>SafeAPI · Rules compiled in C++ · Enforced by the local API</footer></div></div>;
}

