# Milestone 8 release audit — 2026-10-19

**Functional acceptance passed in the working folder and a fresh source copy.** Clean Git checkout provenance is BLOCKED because the supplied folder has no `.git` metadata. Sanitizer execution is BLOCKED on the installed MinGW toolchain (missing ASan/UBSan libraries). These qualifications prevent an unqualified claim that every requested release-audit check passed. No executed final correctness check remains failed.

## Starting state and baseline

The original Milestone 7 scaffold failure report is historical; its remediation had already supplied the real compiler-integrated runtime and dashboard. This checkout also already contained part of Milestone 8: compiler measurement/equivalence drivers, seeded QA tests, comparison/escaping changes, a reliability suite and an `npm run benchmark` entry whose script did not yet exist. No benchmark script, documentation directory or final Milestone 8 gate/report was present. Existing implementations were preserved.

Before source changes, `npm run verify:milestone7` exited **0**. Logs were preserved at `build/m8-resumed-baseline/` (the older `build/m8-baseline/` was retained). Actual baseline: **183 C++ tests**, **8 generated-middleware Node tests**, **12 backend reported tests** (including the parent container), **5 Chromium browser tests**. Builds, compiler help/version, migration/seed and real server smoke all exited 0. The baseline also performed normal `npm ci`. The existing `npm run test:qa` exited 0: three tests covering 512 seeded differential decisions, 80 malformed policies and metadata escaping.

`git status --short` exited **1**: this directory is not a Git repository. No commit history, clean working-tree assertion or original changed-file diff can be supplied. The file inventory below describes this resumed work, not a Git diff.

## Defects reproduced and resolved

1. **Database loss could crash the runtime during post-response audit persistence.** The old reliability test checked health only, which deliberately bypasses auditing. Extending it to a protected request after closing the DB reproduced an uncaught `database is not open` exception. API work now checks DB availability and returns generic 503; the finish callback catches storage failures and emits only `Audit persistence unavailable`. Audit loss after a response remains explicitly documented.
2. **Build-directory failure retained the compilation lock.** Directory creation/source writes happened before the compile try/finally. A deterministic test replaced the directory with a regular file, attempted compilation, restored the directory and retried; the retry failed with `Another compilation is running`. Moving those writes inside try/finally releases the lock and permits recovery. Current policy remains active.

The pre-fix regression command `node --test runtime/backend/tests/reliability.cjs` exited **1**, with both failures captured in `build/m8-reliability-before.log`. After both fixes, `npm run test:backend` exited **0**, all **13 reported tests** passing; evidence: `build/m8-reliability-after.log`. These counts include ten HTTP scenarios, their parent test and two reliability tests.

Extended browser coverage selects a graph node, checks original IR and verification output, and compiles a real guest-write counterexample without activating it. All six browser tests passed. Existing tests continue to cover default/explicit denials, forged/expired identity, ownership, restricted list/detail/export/update responses, artifact tampering, policy activation/rollback, rate limiting, restart persistence and trace correlation.

## Commands and actual final results

Commands are run from the root unless specified. The machine-readable logs retain the resolved executable and complete arguments, stdout/stderr and exit codes. `build/m8-acceptance/results.json` records the final gate; its `milestone7/results.json` expands the installation/build/test steps.

| Command | Exit | Actual result |
| --- | ---: | --- |
| `npm run verify:milestone8` | 0 | All four stages PASS: Milestone 7 gate, QA, docs/examples, demo |
| `npm ci` (inside gate) | 0 | 183 packages installed, 187 audited; npm reported zero vulnerabilities at execution time |
| `npm run build:compiler` | 0 | CMake configure/build; compiler and measurement/equivalence drivers built |
| `build/compiler/safeapi.exe --help` and `--version` | 0 each | Supported CLI printed; version 1.0.0 |
| `npm run test:compiler` | 0 | 183/183 C++ tests |
| `npm run test:milestone6` | 0 | 8/8 generated-middleware tests |
| `npm run test:backend` | 0 | TypeScript build and 13/13 reported tests |
| `npm run build:frontend` | 0 | TypeScript and Vite production build |
| `npm run db:init` | 0 | Temporary SQLite migrations/seed, 5 users and 3 documents |
| `node scripts/smoke-m7.cjs` | 0 | Real compiled server: health/login/own document 200, Bob's document 403 |
| `npx playwright install chromium` | 0 | Browser installation command verified; existing binaries available |
| `npm run test:frontend` | 0 | 6/6 Chromium tests using real production frontend/backend |
| `npm run test:qa` | 0 | 3/3 tests; 512 cross-engine cases and 80 deterministic malformed inputs |
| `npm run check:docs` | 0 | Eleven docs/local links checked; all 10 example policies compile; JSON artifacts parse |
| `npm run demo` | 0 | 18 real HTTP responses matched asserted statuses; artifacts/counterexample/audit saved |
| `npm run benchmark` | 0 | Five recorded trials per size/scenario; raw JSON and report generated |
| `npm run verify:milestone8:clean` | 0 | Fresh source copy: installation, full C++ rebuild and entire correctness gate passed |
| `npm run benchmark` in the fresh copy | 0 | Independently generated measurements/report after correctness checks |
| MinGW `g++ -fsanitize=address,undefined build/sanitizer-probe.cpp -o build/sanitizer-probe.exe` | 1 | Linker cannot find `-lasan` and `-lubsan`; sanitizer execution unavailable |

The fresh copy is `build/m8-clean-wvL1ad/`; `build/m8-clean-result.json` records its location/exit and `build/m8-clean.log` its outer output. Its nested `build/m8-acceptance/` has complete command logs, and `build/benchmarks/` has independent benchmark results. The clean build included fetching Catch2 and compiling all test objects. It emitted existing unused-parameter/style warnings; this is not a warning-free-build claim. Browser logs contain NO_COLOR/FORCE_COLOR environment warnings. The reliability test intentionally emits the generic audit-unavailable message.

The initial sanitizer probe invocation had a PowerShell argument-parsing error; the corrected quoted flag reached the linker and established the missing libraries. This was not a successful sanitizer run. No test assertions were weakened. Final suites report zero skipped/cancelled tests, but unsupported/out-of-scope checks below are listed separately.

## Benchmark measurements

Recorded on Windows x64, AMD Ryzen 7 7735HS, Node v24.19.0, installed GCC/MinGW 14.2. The CMake build type/flags and compiler path are retained in JSON; no Release-optimized build is implied. Five samples follow one compiler warm-up per policy size. Timings are actual measured medians in milliseconds:

| Rules | CLI compile | Graph | Analysis | Bounded verification | Optimization | IR bytes before/after | JS bytes | Sum of explored inputs |
| ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| 10 | 26.298 | 0.125 | 0.051 | 12.613 | 0.673 | 5729/5729 | 13949 | 1440 |
| 50 | 34.745 | 0.540 | 0.135 | 137.748 | 3.115 | 27849/27849 | 27831 | 7200 |
| 100 | 42.061 | 1.250 | 0.260 | 189.240 | 5.681 | 55500/55500 | 45233 | 7200 |

Generated authorization uses 5,000 warm-up calls and five batches of 10,000 calls per case:

| Case | Median batch-average µs/call | Median calls/second |
| --- | ---: | ---: |
| Owner allow | 3.864 | 258776 |
| Non-owner deny | 4.436 | 225434 |
| Explicit deny | 3.269 | 305929 |
| Default deny | 3.005 | 332800 |

The independent fresh-copy CLI medians were 26.953, 32.814 and 43.766 ms for 10/50/100 rules; these are additional observations, not speedup claims. Normal JS CLI compilation excludes bounded verification; it is timed separately by the phase driver. Evaluator throughput excludes HTTP, SQLite, auditing and rate limiting. Batch averages are not individual-request percentiles. Exploration counts repeat contexts across properties; the 50-route cap truncates the largest policy. Node RSS snapshots include the harness; compiler peak memory was not measured. Unchanged IR size is reported honestly. No universal proof or performance improvement is claimed.

Portable retained evidence: [readable benchmark report](docs/benchmark-results/REPORT.md), [raw measurements/environment/statistics](docs/benchmark-results/results.json). These are outside ignored build output so they can accompany source distribution.

## Files created or changed in this continuation

- Runtime fixes: `runtime/backend/src/app.ts`, `runtime/backend/src/policy.ts`.
- Regression/browser tests: `runtime/backend/tests/reliability.cjs`, `runtime/frontend/tests/dashboard.spec.ts`.
- Commands: `scripts/benchmark.cjs`, `scripts/demo.cjs`, `scripts/check-docs.cjs`, `scripts/verify-m8.cjs`, `scripts/verify-clean.cjs`, root `package.json`.
- Example: `examples/demo-counterexample.safe`.
- Documentation: README, this report, all eleven requested `docs/*.md` documents, `docs/benchmark-results/{REPORT.md,results.json}`.
- Evidence: resumed baseline, failure/fix logs, sanitizer probe, browser installation/test logs, final gate, fresh-copy gate, measured benchmark artifacts and executable demo artifacts under `build/`.

The existing compiler tools/QA/earlier fixes were reused; they were not represented as newly implemented during this continuation. Normal `npm ci` used the existing root lockfile.

## Demonstration and documentation

Use [the 8–12 minute faculty guide](docs/DEMO_GUIDE.md). `npm run demo` generates lexer tokens, parser count, original/optimized IR, graph, security findings, middleware/manifest, concrete counterexample, observed HTTP statuses and real audit/traces. It proves the scripted sequence against a temporary real runtime, including Alice 200/403 ownership behavior, restricted-field 403, successful activation, invalid compilation 422, rejected reload 409, last-known-good preservation and rollback restoring 200. It does not save bearer tokens or change the user's persistent demo data.

The [architecture](docs/ARCHITECTURE.md), [compiler design](docs/COMPILER_DESIGN.md), [implemented language profile](docs/LANGUAGE_SPEC.md), [security model](docs/SECURITY_MODEL.md), [threat model](docs/THREAT_MODEL.md), [algorithms](docs/ALGORITHMS.md), [API reference](docs/API_REFERENCE.md), [testing workflow](docs/TESTING.md), [benchmark methodology](docs/BENCHMARKS.md) and [research limitations](docs/RESEARCH_AND_LIMITATIONS.md) describe actual source behavior. Documentation review explicitly corrected aspirational import support and optimizer rollback/common-condition claims. Automated checks validate files/links/examples, not the truth of all prose.

## Final acceptance table

| Requirement | Status | Evidence or limitation |
| --- | --- | --- |
| Current-checkout baseline | PASS | Milestone 7 rerun before edits, saved logs |
| Dependency installation and fresh C++ configuration/build | PASS | Fresh-copy gate exit 0 |
| Compiler help/version, C++ and generated middleware | PASS | 183 C++ and 8 Node tests |
| Backend build, migrations, seed, HTTP authorization | PASS | 13 reported tests, smoke and demo |
| Activation, failed reload, rollback, restart persistence | PASS | Real backend integration scenarios |
| Frontend production build and browser tests | PASS | 6 Chromium tests |
| Deterministic differential/fuzz QA | PASS | 512 decisions, 80 malformed inputs and escaping regression |
| Reproducible benchmarks and report generation | PASS | Original and fresh-copy runs; retained raw JSON |
| Documentation/example consistency and faculty demo | PASS | 11 docs, 10 compiled examples, 18 asserted HTTP responses |
| Fresh source-copy correctness acceptance | PASS | `build/m8-clean-result.json` |
| Clean Git checkout / committed-change and history audit | BLOCKED | No `.git` metadata supplied |
| ASan/UBSan compiler execution | BLOCKED | Installed MinGW lacks sanitizer runtime libraries |
| Compiler peak-memory benchmark | NOT RUN | Reliable portable measurement not implemented |
| Legacy Python implementation tests | NOT RUN | Outside the supported C++/runtime entry points |
| External production security audit | NOT RUN | This is a local demonstration, not certification |

Remaining limits include public demo credentials, trusted host/compiler, synchronous SQLite, per-process rate limits, post-response audit-loss window, no publisher signatures, bounded/heuristic verification, finite expression-equivalence coverage, unresolved import linking, shared field read/write permissions and operator lockout capability. A narrow source/configuration scan found no common OpenAI/AWS token or private-key patterns; this is not an exhaustive secret or Git-history audit. See the threat model for boundaries. No known final regression remains in the tested scope; broader language/production claims remain explicitly unverified.
