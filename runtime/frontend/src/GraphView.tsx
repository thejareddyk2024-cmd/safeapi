import { useState } from 'react';
import { Graph } from './api';
export function GraphView({ graph }: { graph?: Graph }) {
  const [search, setSearch] = useState(''), [selected, setSelected] = useState<number | null>(null);
  if (!graph) return <p>No graph artifact is available for this build.</p>;
  const nodes = graph.nodes.filter(n => `${n.name} ${n.kind}`.toLowerCase().includes(search.toLowerCase()));
  const positions = new Map(nodes.map((n, i) => [n.id, { x: 145 + (i % 3) * 290, y: 50 + Math.floor(i / 3) * 100 }]));
  const edges = graph.edges.filter(e => positions.has(e.from) && positions.has(e.to));
  return <><label>Search graph<input value={search} onChange={e => setSearch(e.target.value)} placeholder="Role, endpoint, resource…" /></label>
    <p>{nodes.length} nodes · {edges.length} relationships · select a node to inspect</p>
    <div className="graph"><svg aria-label="Policy interaction graph" role="img" viewBox={`0 0 880 ${Math.max(200, Math.ceil(nodes.length / 3) * 100)}`}>
      {edges.map((edge, i) => { const a = positions.get(edge.from)!, b = positions.get(edge.to)!; return <line key={i} x1={a.x} y1={a.y} x2={b.x} y2={b.y} stroke={selected === edge.from || selected === edge.to ? '#17765e' : '#d0d9d4'} strokeWidth={selected === edge.from || selected === edge.to ? 3 : 1} />; })}
      {nodes.map(node => { const p = positions.get(node.id)!; return <g key={node.id} tabIndex={0} role="button" aria-label={node.name} onClick={() => setSelected(node.id)} onKeyDown={e => { if (e.key === 'Enter' || e.key === ' ') setSelected(node.id); }}>
        <rect x={p.x - 130} y={p.y - 25} width="260" height="56" rx="9" fill={selected === node.id ? '#d5eee3' : '#fff'} stroke="#6a8c7a" />
        <text x={p.x} y={p.y - 6} textAnchor="middle" fontSize="10" fill="#64766d">{node.kind}</text><text x={p.x} y={p.y + 14} textAnchor="middle" fontSize="12">{node.name}</text>
      </g>; })}
    </svg></div>
    {selected !== null && <div className="panel"><h3>{graph.nodes.find(n => n.id === selected)?.name}</h3><ul>{graph.edges.filter(e => e.from === selected || e.to === selected).map((e, i) => <li key={i}>{graph.nodes.find(n => n.id === e.from)?.name} → {e.kind} → {graph.nodes.find(n => n.id === e.to)?.name}</li>)}</ul></div>}
  </>;
}
