import { useEffect, useState } from 'react';
import { Build, checked } from './api';
import { SixStages } from './SixStages';

interface Token { kind: string; value: string; line: number; column: number }
interface Step { action: string; rule: string; token: string; value: string; position: number; line: number; column: number; depth: number }
interface Statement { kind: string; line: number; column: number; start: number; end: number; endLine: number }
interface Inspection { buildId: string; tokens: Token[]; statements: Statement[]; steps: Step[]; errors: number; diagnostics: string; truncated: boolean }
const decisions = [
  ['VERSION', 'parse_version', 'Version declaration', 'Consume VERSION followed by a string.'],
  ['ROLE', 'parse_role', 'Role declaration', 'Read a role name, optional inheritance and properties.'],
  ['API', 'parse_endpoint', 'API declaration', 'Read a route and its authentication / rate-limit block.'],
  ['ALLOW / DENY → FIELD', 'parse_field_permission', 'Field permission', 'Read field names, ON route and FOR ROLE list.'],
  ['ALLOW / DENY → HTTP method', 'parse_rule', 'Access rule', 'Read method, route, ROLE list and optional IF expression.'],
  ['RESOURCE', 'parse_resource', 'Resource declaration', 'Read the resource name and typed fields.'],
  ['OWNER', 'parse_ownership', 'Ownership rule', 'Read ownership declaration.'],
  ['POLICY', 'parse_policy', 'Policy declaration', 'Read policy metadata and nested statements.'],
  ['IMPORT', 'parse_import', 'Import declaration', 'Read the import path.'],
  ['INVARIANT', 'parse_invariant', 'Invariant declaration', 'Read an invariant expression.'],
  ['TEST', 'parse_test', 'Test declaration', 'Read a named group of policy test cases.'],
];

export function CompilerStages({ build, source, token, onCompile, busy }: { build: Build | null; source: string; token: string; onCompile: () => void; busy: boolean }) {
  const [data, setData] = useState<Inspection | null>(null), [error, setError] = useState('');
  const [loading, setLoading] = useState(false), [selection, setSelection] = useState('all');
  const [tab, setTab] = useState('Parser trace'), [cursor, setCursor] = useState(0), [query, setQuery] = useState('');
  useEffect(() => {
    let live = true;
    setData(null); setError(''); setSelection('all'); setCursor(0);
    if (!build) return;
    setLoading(true);
    checked<Inspection>(`/api/admin/builds/${build.id}/stages`, token).then(result => { if (live) setData(result); })
      .catch(e => { if (live) setError(e.message); }).finally(() => { if (live) setLoading(false); });
    return () => { live = false; };
  }, [build?.id, token]);
  const selected = selection === 'all' ? undefined : data?.statements[Number(selection)];
  const inRange = (item: { line: number }) => !selected || (item.line >= selected.line && item.line <= selected.endLine);
  const steps = (data?.steps || []).map((s, index) => ({ ...s, index })).filter(inRange);
  const current = steps[Math.min(cursor, Math.max(0, steps.length - 1))];
  const tokens = (data?.tokens || []).map((t, index) => ({ ...t, index })).filter(inRange).filter(t => `${t.kind} ${t.value}`.toLowerCase().includes(query.toLowerCase()));
  const lines = (build?.source || '').split('\n');
  const statementText = (s: Statement) => lines.slice(s.line - 1, s.endLine).join('\n').trim();
  return <>
    <section className="inspection-banner"><div><span className="eyebrow">LIVE COMPILER OUTPUT</span><h2>Inside the compiler</h2><p>Inspect tokens, parser execution and the structures produced from your saved policy.</p></div><button className="primary" disabled={busy} onClick={onCompile}>Check draft & inspect</button></section>
    <p className="hint">{build ? `Inspecting build ${build.id.slice(0, 8)} · ${build.status}. ${build.source === source ? 'Matches your current draft.' : 'Your draft has changed. Check it to update these results.'}` : 'Check your draft to create an inspectable build.'}</p>
    {loading && <p role="status">Reading the compiler’s execution trace…</p>}{error && <p role="alert" className="error">{error}</p>}
    {data && <>
      <div className="metrics"><section><small>TOKENS, INCLUDING EOF</small><strong>{data.tokens.length}</strong></section><section><small>TOP-LEVEL STATEMENTS</small><strong>{data.statements.length}</strong></section><section><small>PARSER EVENTS</small><strong>{data.steps.length}</strong></section><section><small>LEXER / PARSER ERRORS</small><strong>{data.errors}</strong></section></div>
      <div className="inspection-layout"><section className="panel inspection-main">
        <div className="form-row"><label>Filter by rule or declaration<select value={selection} onChange={e => { setSelection(e.target.value); setCursor(0); }}><option value="all">Entire policy</option>{data.statements.map((s, i) => <option key={i} value={i}>Line {s.line} · {s.kind} · {lines[s.line - 1]?.trim().slice(0, 90)}</option>)}</select></label></div>
        <SixStages build={build} range={selected} onDetail={setTab}>
          {stage => <>
            {stage === 1 && <div className="stage-tabs" role="tablist" aria-label="Parsing views">{['Parser trace', 'Syntax tree', 'Decision table'].map(name => <button key={name} role="tab" aria-selected={tab === name} onClick={() => setTab(name)}>{name}</button>)}</div>}
        {stage === 1 && tab === 'Parser trace' && <><h3>Recursive-descent execution</h3><p>Each row is recorded inside the C++ parser. Enter calls a grammar routine; Consume advances one token; Return exits a routine. Return alone does not mean success. Line filters include boundary events on the selected statement’s lines.</p>{data.truncated && <p className="notice">Trace limited to the first 20,000 events.</p>}
          <div className="trace-controls"><button disabled={cursor === 0} onClick={() => setCursor(0)}>First</button><button disabled={cursor === 0} onClick={() => setCursor(c => c - 1)}>Previous</button><span>Event {steps.length ? Math.min(cursor + 1, steps.length) : 0} of {steps.length}</span><button disabled={cursor >= steps.length - 1} onClick={() => setCursor(c => c + 1)}>Next</button><button disabled={!steps.length || cursor >= steps.length - 1} onClick={() => setCursor(steps.length - 1)}>Last</button></div>
          {current && <div className="current-step"><span className="pill">{current.action}</span><h3>{current.rule}</h3><p>Lookahead: <strong>{current.token}</strong> {current.value && `“${current.value}”`} · token {current.position} · nesting {current.depth} · line {current.line}:{current.column}</p></div>}
          <div className="table-scroll trace-table"><table><thead><tr><th>Event</th><th>Action</th><th>Parser routine</th><th>Lookahead</th><th>Location</th><th>Depth</th></tr></thead><tbody>{steps.slice(Math.max(0, cursor - 5), cursor + 16).map(s => <tr key={s.index} aria-selected={s.index === current?.index} onClick={() => setCursor(steps.indexOf(s))}><td>{s.index + 1}</td><td>{s.action}</td><td>{s.rule}</td><td>{s.token} {s.value}</td><td>{s.line}:{s.column}</td><td>{s.depth}</td></tr>)}</tbody></table></div><p className="hint">Showing a window around the selected event. Use Next / Last to explore the complete trace.</p></>}
        {stage === 0 && <><h3>Lexical analysis</h3><p>These tokens come from the actual lexer. Whitespace and comments are skipped. Routes are assembled from several tokens.</p><label>Find a token<input value={query} onChange={e => setQuery(e.target.value)} placeholder="ROLE, IDENTIFIER, documents…" /></label><div className="table-scroll trace-table"><table><thead><tr><th>Index</th><th>Token kind</th><th>Value</th><th>Line : column</th></tr></thead><tbody>{tokens.map(t => <tr key={t.index}><td>{t.index}</td><td>{t.kind}</td><td>{t.value || '—'}</td><td>{t.line}:{t.column}</td></tr>)}</tbody></table></div>{!tokens.length && <p>No tokens match this filter.</p>}</>}
        {stage === 1 && tab === 'Syntax tree' && <><h3>Program → statements</h3><p>Actual top-level AST node kinds and source spans. This is a statement outline; nested expressions are visible through the parser trace and IR.</p><div className="syntax-outline">{data.statements.map((s, i) => ({s, i})).filter(({s}) => inRange(s)).map(({s, i}) => <article key={i}><span className="pill">{s.kind}</span><small>Line {s.line}:{s.column} – {s.endLine} · bytes {s.start}–{s.end}</small><pre>{statementText(s)}</pre></article>)}</div></>}
        {stage === 1 && tab === 'Decision table' && <><h3>Lookahead → parser routine</h3><p>This reference summarizes the implemented dispatch functions. SafeAPI uses recursive descent, so there is no SLR ACTION/GOTO table or LR state stack. The trace shows the routine calls used by this parser.</p><div className="table-scroll"><table><thead><tr><th>Lookahead</th><th>Routine</th><th>Meaning</th></tr></thead><tbody>{decisions.filter(d => !selected || d[2] === selected.kind).map(d => <tr key={d[0]}><td>{d[0]}</td><td>{d[1]}</td><td>{d[3]}</td></tr>)}</tbody></table></div><h3>Expression precedence</h3><p>Lowest to highest: OR → AND → comparison → unary NOT → primary expressions. Parentheses group an expression. This is implemented by nested parse functions.</p></>}
          </>}
        </SixStages>
      </section><aside className="inspection-notes"><section className="panel"><h3>Selected source</h3><p>{selected ? `${selected.kind} · line ${selected.line}` : 'Complete saved policy'}</p><pre className="source-preview">{selected ? statementText(selected) : build?.source}</pre></section><section className="panel"><h3>What to explain</h3><p>1. Characters become tokens.</p><p>2. Lookahead chooses a parsing routine.</p><p>3. Routines consume tokens and build syntax nodes.</p><p>4. Semantic analysis checks meaning before IR and code generation.</p><small>Inspection reruns lexing and parsing on this saved build. It does not activate or change any rules.</small></section></aside></div>
      {data.diagnostics && <section className="panel"><h3>Lexer and parser diagnostics</h3><pre>{data.diagnostics.replace(/\x1b\[[0-9;]*m/g, '')}</pre></section>}
    </>}
  </>;
}
