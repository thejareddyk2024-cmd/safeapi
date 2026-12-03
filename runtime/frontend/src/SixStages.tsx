import { ReactNode, useState } from 'react';
import { Build } from './api';
const names = ['Lexical analysis', 'Parsing', 'Semantic analysis', 'Intermediate representation', 'Analysis & optimization', 'Code generation'];
const explanations = [
  'Source characters become keywords, identifiers, operators and values. The token table below shows the selected statement’s actual tokens.',
  'Tokens are checked against the grammar and organized into syntax statements. Explore the recorded parser calls, syntax outline and decision table below.',
  'The compiler checks declared roles, inheritance, resource fields and expression types across the policy before lowering it to IR.',
  'Checked statements become structured policy instructions. Below are the original access rules linked to the selected source lines.',
  'The compiler analyzes policy interactions and transforms its IR. Compare the mapped rules and review findings attached to these source lines.',
  'Optimized instructions become JavaScript middleware. Source mappings connect access rules to the generated code used for enforcement.'
];
function text(v: unknown): string {
  if (v == null) return 'Not available';
  if (Array.isArray(v)) return v.map(text).join('; ') || 'None';
  if (typeof v === 'object') return Object.entries(v).map(([k,x]) => `${k}: ${text(x)}`).join(' · ');
  return String(v);
}
function Records({rows}: {rows: Record<string,unknown>[]}) {
  return <>{rows.map((r,i) => <dl className="readable ir-entry" key={i}>{Object.entries(r).map(([k,v]) => <div key={k}><dt>{k}</dt><dd>{text(v)}</dd></div>)}</dl>)}</>;
}
export function SixStages({build, range, onDetail, children}: {build: Build | null; range?: {line:number; endLine:number}; onDetail:(tab:string)=>void; children:(stage:number)=>ReactNode}) {
  const [stage,setStage] = useState(0);
  const original = build?.artifacts['policy.original-ir.json'] as Record<string,unknown> | undefined;
  const optimized = build?.artifacts['policy.ir.json'] as Record<string,unknown> | undefined;
  const maps = (build?.artifacts['policy.source-map.json'] as {mappings?: {rule:string; source_line:number; generated_line:number; desc:string}[]})?.mappings || [];
  const includes = (line:number) => !range || line >= range.line && line <= range.endLine;
  const matched = maps.filter(m => includes(m.source_line));
  const ids = new Set(matched.map(m => Number(m.rule.replace('rule#',''))));
  const rows = (ir: typeof original) => ((ir?.rules || []) as Record<string,unknown>[]).filter(r => !range || ids.has(Number(r.id)));
  const allOriginalRules = (original?.rules || []) as Record<string,unknown>[];
  const allOptimizedRules = (optimized?.rules || []) as Record<string,unknown>[];
  const ruleKey = (r: Record<string,unknown>) => JSON.stringify({action:r.action,method:r.method,route:r.route,role:r.role,requireAuth:r.requireAuth,condition:r.condition});
  const optimizedCounts = new Map<string,number>();
  for (const rule of allOptimizedRules) optimizedCounts.set(ruleKey(rule),(optimizedCounts.get(ruleKey(rule)) || 0)+1);
  const originalCounts = new Map<string,{rule:Record<string,unknown>;count:number}>();
  for (const rule of allOriginalRules) { const key=ruleKey(rule), group=originalCounts.get(key); if(group) group.count++; else originalCounts.set(key,{rule,count:1}); }
  const removedDuplicates = [...originalCounts].flatMap(([key,group]) => Array.from({length:Math.max(0,group.count-(optimizedCounts.get(key)||0))},()=>group.rule));
  const findings = ((build?.artifacts['policy.analysis.json'] as {findings?: {line:number; title:string; explanation:string; remediation:string}[]})?.findings || []).filter(f => includes(f.line));
  const code = String(build?.artifacts['policy.generated.js'] || '').split('\n');
  return <section className="six-stages"><h2>Follow this policy through six stages</h2><p>The selection above stays active as you move through the stages. Shared declarations are shown as whole-policy context.</p>
    <div className="stage-tabs" role="tablist" aria-label="Six compilation stages">{names.map((n,i) => <button key={n} role="tab" aria-selected={stage===i} onClick={() => {setStage(i); if(i===0) onDetail('Tokens'); if(i===1) onDetail('Parser trace'); }}>{i+1}. {n}</button>)}</div>
    <div role="tabpanel" aria-label={names[stage]}><h3>{stage+1}. {names[stage]}</h3><p className="notice">{explanations[stage]}</p>
    {children(stage)}
    {stage===2 && <><p>{build?.status==='valid' ? 'Semantic checks completed successfully for this build.' : 'Compilation failed; the diagnostics below identify the reported failure. Individual semantic checks are not recorded as a trace.'}</p><h3>Declared roles and inheritance (policy context)</h3><p>{text(original?.roles)}</p><h3>Resource field types (policy context)</h3><p>{text(original?.resources)}</p><h3>Resolved access rules for the selection</h3><Records rows={rows(original)} />{build?.diagnostics && <pre>{build.diagnostics.replace(/\x1b\[[0-9;]*m/g,'')}</pre>}</>}
    {stage===3 && <><Records rows={rows(original)} /><details><summary>Other instructions and declarations (whole policy)</summary>{Object.entries(original || {}).filter(([k])=>k!=='rules').map(([k,v])=><section key={k}><h3>{k}</h3><p>{text(v)}</p></section>)}</details></>}
    {stage===4 && <><h3>Findings for these source lines</h3>{findings.map((f,i)=><article key={i}><strong>{f.title}</strong><p>{f.explanation}</p><p>Suggested change: {f.remediation}</p></article>)}{!findings.length && <p>{build?.status==='valid' ? 'No findings attached to these lines; this is not a proof of security.' : 'Analysis output unavailable for this failed build.'}</p>}<div className="metrics"><section><small>RULES BEFORE</small><strong>{allOriginalRules.length}</strong></section><section><small>RULES AFTER</small><strong>{allOptimizedRules.length}</strong></section><section><small>EXACT DUPLICATES REMOVED</small><strong>{removedDuplicates.length}</strong></section></div><p>The optimization pass compares complete access-rule instructions and removes exact duplicates. This reduces repeated checks without changing the policy decision. These counts cover the whole policy because optimization runs on the complete intermediate representation.</p>{removedDuplicates.length>0&&<><h3>Redundant rules removed by deduplication</h3><p>These rule shapes appeared more times before optimization than after:</p><Records rows={removedDuplicates}/></>}{allOriginalRules.length>allOptimizedRules.length&&removedDuplicates.length===allOriginalRules.length-allOptimizedRules.length&&<p className="notice">Verified for this build: {allOriginalRules.length} access rules became {allOptimizedRules.length}; {removedDuplicates.length} exact duplicate instructions were removed.</p>}<p>Optimization counts are whole-policy totals, even when the source selector above focuses on one rule.</p></>}
    {stage===5 && <>{matched.map((m,i)=>{const next=maps.find(n=>n.generated_line>m.generated_line);return <article key={i}><h3>{m.rule}: {m.desc}</h3><p>Source line {m.source_line} → generated line {m.generated_line}</p><pre>{code.slice(m.generated_line-1,next?next.generated_line-1:m.generated_line+8).join('\n')}</pre></article>})}<details><summary>Complete middleware (whole policy)</summary><pre>{code.join('\n') || 'No code generated for this build.'}</pre></details><p>Enabling the checked build makes this middleware enforce subsequent API requests.</p></>}
    {stage>=2 && range && !matched.length && <p>This declaration has no direct access-rule source mapping. Its contribution is part of shared policy context; choose Entire policy to inspect all output.</p>}
    </div><div className="actions"><button disabled={stage===0} onClick={()=>{setStage(stage-1);if(stage===1)onDetail('Tokens');if(stage===2)onDetail('Parser trace');}}>Previous stage</button><button disabled={stage===5} onClick={()=>{setStage(stage+1);if(stage===0)onDetail('Parser trace');}}>Next stage</button></div>
  </section>;
}
