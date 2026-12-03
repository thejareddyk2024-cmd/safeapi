// Real measurements, deliberately separate from correctness acceptance.
const fs = require('node:fs'), path = require('node:path'), os = require('node:os');
const { spawnSync } = require('node:child_process');
const { performance } = require('node:perf_hooks');
const root = path.resolve(__dirname, '..');
const out = path.join(root, 'build/benchmarks');
fs.mkdirSync(out, { recursive: true });
const env = { ...process.env };
if (process.platform === 'win32') {
  for (const k of Object.keys(env)) if (k.toLowerCase() === 'path') delete env[k];
  env.PATH = `C:/Program Files/CodeBlocks/MinGW/bin;${process.env.PATH || process.env.Path || ''}`;
}
const exe = name => path.join(root, 'build/compiler', name + (process.platform === 'win32' ? '.exe' : ''));
function run(command, args) {
  const r = spawnSync(command, args, { env, encoding: 'utf8', timeout: 120000, maxBuffer: 16 * 1024 * 1024 });
  if (r.status !== 0) throw new Error(`${command} exited ${r.status}: ${r.error || r.stderr}`);
  return r.stdout;
}
function summary(xs) {
  const sorted = [...xs].sort((a, b) => a - b), mean = xs.reduce((a, b) => a + b, 0) / xs.length;
  return { n: xs.length, min: sorted[0], median: sorted[Math.floor(xs.length / 2)], mean,
    p95: sorted[Math.ceil(xs.length * .95) - 1], max: sorted.at(-1),
    stddev: Math.sqrt(xs.reduce((s, x) => s + (x - mean) ** 2, 0) / xs.length) };
}
const trials = 5, warmups = 1;
const result = { measuredAt: new Date().toISOString(), environment: { platform: process.platform, release: os.release(), arch: os.arch(),
  cpu: os.cpus()[0]?.model, logicalCPUs: os.cpus().length, node: process.version,
  compiler: run(exe('safeapi'), ['--version']).trim(),
  cmakeCache: fs.readFileSync(path.join(root, 'build/CMakeCache.txt'), 'utf8').split(/\r?\n/).filter(l => /^(CMAKE_BUILD_TYPE|CMAKE_CXX_COMPILER|CMAKE_CXX_FLAGS)(:|_)/.test(l)) },
  methodology: { trials, warmups, sizes: [10, 50, 100], authorizationWarmup: 5000, authorizationCallsPerTrial: 10000,
    note: 'Compiler wall time includes process launch and disk writes; phase timings are in-process. Authorization is synchronous generated evaluator only, excludes HTTP, SQLite and audit. No baseline speedup claim.',
    memory: 'Node RSS snapshots only, includes harness and loaded modules; compiler peak RSS unavailable on this portable harness.' }, compilation: [], authorization: [] };
for (const size of result.methodology.sizes) {
  const input = path.join(out, `policy-${size}.safe`), bundle = path.join(out, `bundle-${size}`);
  let source = 'VERSION "1.0"\nROLE user\n';
  for (let i = 0; i < size; i++) source += `API /r${i} { REQUIRE AUTHENTICATION }\nALLOW GET /r${i} ROLE user IF resource.ownerId == request.user.id\n`;
  fs.writeFileSync(input, source);
  const samples = [];
  for (let i = -warmups; i < trials; i++) {
    const phase = JSON.parse(run(exe('safeapi_measure'), [input]));
    const start = performance.now();
    run(exe('safeapi'), [input, '-f', 'js', '--output-dir', bundle]);
    const wall_ms = performance.now() - start;
    if (i >= 0) samples.push({ wall_ms, ...phase });
  }
  const artifacts = Object.fromEntries(fs.readdirSync(bundle).map(name => [name, fs.statSync(path.join(bundle, name)).size]));
  const stats = { wall_ms: summary(samples.map(s => s.wall_ms)) };
  for (const key of Object.keys(samples[0].timings)) stats[key] = summary(samples.map(s => s.timings[key]));
  result.compilation.push({ rules: size, sourceBytes: Buffer.byteLength(source), artifacts, samples, summary: stats });
  console.log(`Measured ${size} rules: compile median ${stats.wall_ms.median.toFixed(3)} ms`);
}
const runtimeSource = path.join(root, 'examples/runtime-demo.safe'), runtimeBundle = path.join(out, 'runtime');
run(exe('safeapi'), [runtimeSource, '-f', 'js', '--output-dir', runtimeBundle]);
const generated = require(path.join(runtimeBundle, 'policy.generated.js'));
for (const [name, ctx, expected] of [
  ['owner-allow', { method: 'GET', path: '/api/documents/alice-private', role: 'user', userId: 'alice', authenticated: true, resource: { ownerId: 'alice' } }, true],
  ['non-owner-deny', { method: 'GET', path: '/api/documents/bob-private', role: 'user', userId: 'alice', authenticated: true, resource: { ownerId: 'bob' } }, false],
  ['explicit-deny', { method: 'DELETE', path: '/api/documents/alice-private', role: 'guest', userId: 'guest', authenticated: true, resource: {} }, false],
  ['default-deny', { method: 'GET', path: '/unknown', role: 'user', userId: 'alice', authenticated: true, resource: {} }, false]
]) {
  for (let i = 0; i < 5000; i++) generated.safeapi_authorize(ctx);
  const samples = [];
  for (let trial = 0; trial < trials; trial++) {
    let allowed = 0;
    const start = performance.now();
    for (let i = 0; i < 10000; i++) allowed += Number(generated.safeapi_authorize(ctx).allowed);
    const ms = performance.now() - start;
    if (allowed !== (expected ? 10000 : 0)) throw new Error(`Wrong benchmark decision: ${name}`);
    samples.push({ elapsed_ms: ms, mean_us_per_call: ms * 1000 / 10000, calls_per_second: 10000 * 1000 / ms, allowed, node_rss_bytes: process.memoryUsage().rss });
  }
  result.authorization.push({ name, samples, latency_us: summary(samples.map(s => s.mean_us_per_call)), throughput: summary(samples.map(s => s.calls_per_second)) });
}
fs.writeFileSync(path.join(out, 'results.json'), JSON.stringify(result, null, 2));
let report = `# Measured SafeAPI benchmarks\n\nMeasured ${result.measuredAt}. ${result.environment.cpu}; ${process.platform}/${process.arch}; Node ${process.version}.\n\nFive recorded trials after one warm-up per policy size. Full environment, raw samples and summary statistics: [results.json](results.json). Build flags are in JSON; comparisons require identical flags and hardware.\n\n| Rules | Source bytes | CLI median ms | Graph median ms | Analysis median ms | Verification median ms | Optimization median ms | IR before/after bytes | JS bytes | Explored inputs sum |\n| ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |\n`;
for (const c of result.compilation) {
  const s = c.summary, r = c.samples[0];
  report += `| ${c.rules} | ${c.sourceBytes} | ${s.wall_ms.median.toFixed(3)} | ${s.graph_ms.median.toFixed(3)} | ${s.analysis_ms.median.toFixed(3)} | ${s.verification_ms.median.toFixed(3)} | ${s.optimization_ms.median.toFixed(3)} | ${r.ir_before_bytes}/${r.ir_after_bytes} | ${r.js_bytes} | ${r.explored_inputs_sum} |\n`;
}
report += '\nAuthorization: 5,000 warm-up calls per case; five batches of 10,000 calls. Latency is the batch mean, not individual request tail latency.\n\n| Case | Median batch mean µs/call | Median calls/s |\n| --- | ---: | ---: |\n';
for (const a of result.authorization) report += `| ${a.name} | ${a.latency_us.median.toFixed(3)} | ${a.throughput.median.toFixed(0)} |\n`;
report += '\nCLI measurements include process startup and file output; phases use the real compiler library, with verification timed separately. Authorization excludes HTTP, database, audit and rate limiting. Explored counts sum across properties and repeat inputs; they are not unique states. Verification is bounded (50 route samples), so larger policies can truncate coverage. Node RSS snapshots include this harness; compiler peak memory is not measured. No optimization speedup or production capacity is claimed.\n';
fs.writeFileSync(path.join(out, 'REPORT.md'), report);
console.log(`Raw measurements and report: ${out}`);
