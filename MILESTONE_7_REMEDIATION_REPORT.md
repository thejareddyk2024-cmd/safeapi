# Milestone 7 remediation completion report

Date: 2026-10-19. Scope: implement the missing local runtime and dashboard, preserve the existing compiler, and pass the remediation acceptance gate. **Gate passed. Milestone 8 has not been started.**

## Root causes and fixes

1. The configured backend was an in-memory policy scaffold; the frontend only fetched health. Implemented the actual API, SQLite storage, compiler integration, authorization, and dashboard instead of re-auditing the scaffold.
2. Workspace installation retained nested frontend build-tool entries that were not materialized on this Windows/npm checkout. Added shared root Vite/React-plugin tooling while keeping frontend declarations; regenerated and retained the root lockfile. Normal `npm ci` now installs and builds successfully. Placeholder tests were replaced.
3. Comparison IR used token display strings such as `'=='`, while the interpreter/code generator expected `==`. This caused legitimate ownership checks to fail. Normalized comparison operators during existing IR lowering and added a C++ ownership regression. Generated middleware now includes source coordinates in audit callbacks as well.
4. The verification wrapper initially lost Windows PATH because environment-key casing differed. It now preserves and normalizes PATH and includes Node's executable directory. The initial failed install log is retained at `build/m7-install-first-attempt.log`.
5. An initial backend test glob accidentally included the browser-server helper. Renamed the helper and narrowed the test command to the actual suite. The final tests complete and stop their servers.

## Implemented functionality

- SQLite migration 002, idempotent seed data (five users, three private documents), stored sessions, policy builds/findings, active/previous policy state, audit events and traces. Existing legacy schema/files were retained.
- Credential-checked, expiring local-demo bearer sessions; roles from SQLite and resource ownership from actual records. Client role and ownership claims are ignored.
- All required profile/document/list/update/delete/export/admin/health routes. Generated middleware controls authorization. Generated field evaluation filters list/detail/export output and validates writes; immutable IDs/ownership cannot be reassigned. Configured policy rate limits return 429.
- Real compiler CLI invocation, original/optimized IR, findings, graph, generated code, manifest and verification outputs. Compilation creates a candidate; separate validated activation swaps one snapshot. Invalid builds and tampered artifacts cannot replace the current policy. Rollback and restart persistence work.
- Manifest compatibility and legacy FNV integrity validation plus additional SHA-256 artifact digests pinned in SQLite. Only server-created build IDs can be loaded.
- Request IDs correlated with persisted final decisions, principals, policy build IDs, rule IDs/source coordinates and audit actions, without logging tokens or document contents.
- React dashboard with overview, policy editor, severity-filtered findings, selectable/searchable SVG graph, original/optimized IR, verification, generated code, real HTTP playground, audit/traces, policy activation/rollback and local-demo documentation. Loading, empty, error and responsive states are implemented.

## Files created or changed

- Compiler: `compiler/src/typed_ir.cpp`, `compiler/src/js_codegen.cpp`, `tests/test_milestone6.cpp`, `tests/milestone6-gate.cjs`.
- Runtime policy: `examples/runtime-demo.safe`.
- Backend: `runtime/backend/src/{app,database,policy,seed,server}.ts`, `runtime/backend/db/migrations/002_runtime.sql`, `runtime/backend/scripts/{init-db,migrate}.ts`, `runtime/backend/tests/{runtime.cjs,browser-server.js}`, backend package manifest.
- Frontend: `runtime/frontend/src/{App.tsx,App.css,index.css,api.ts,GraphView.tsx}`, `vite.config.ts`, `playwright.config.ts`, `tests/dashboard.spec.ts`, frontend package manifest.
- Workspace: root `package.json`, `package-lock.json`, `.gitignore`, `.env.example`, `scripts/{compiler,smoke-m7,verify-m7}.cjs`, `README.md`, this report.
- Acceptance artifacts: `build/m7-acceptance/` command logs and `results.json`; `build/m7-dashboard.png` is a screenshot from the real browser test, visually inspected.

## Actual final commands and results

Final invocation: `npm run verify:milestone7` — **exit 0**. This executes the following sequentially and saves each command, arguments, actual exit code and complete output in `build/m7-acceptance/results.json` and adjacent logs.

| Command | Exit | Meaningful result |
| --- | ---: | --- |
| `npm ci` | 0 | Installed 183 packages; audited 187; npm reported 0 vulnerabilities. Normal install scripts enabled. |
| `npm run build:compiler` | 0 | CMake configuration/generation and C++ compiler/test build succeeded. |
| `build/compiler/safeapi.exe --help` | 0 | Actual supported formats/options printed. |
| `build/compiler/safeapi.exe --version` | 0 | Compiler 1.0.0, existing Milestone 6 pipeline. |
| `npm run test:compiler` | 0 | 182/182 C++ tests passed. |
| `npm run test:milestone6` | 0 | 8/8 executable Node middleware tests passed. |
| `npm run test:backend` | 0 | TypeScript build passed; all 10 HTTP integration scenarios passed. Node reports 11 tests including the parent test. |
| `npm run build:frontend` | 0 | TypeScript and Vite production build passed; 30 modules transformed. |
| `npm run db:init` | 0 | Actual temporary SQLite migration/seed: 5 users, 3 documents. |
| `node scripts/smoke-m7.cjs` | 0 | Started the compiled server entry point: health 200, SQLite ready, login 200, Alice own document 200, Bob's document 403. |
| `npm run test:frontend` | 0 | 5/5 Chromium browser tests passed against the production frontend and actual backend. |

Additional setup: `npx playwright install chromium` — exit 0; downloaded the actual Chromium/FFmpeg/headless browser runtime. Normal `npm install` commands used to repair tooling completed with exit 0; the final clean install above verifies the resulting lockfile.

Earlier development attempts failed while the missing Vite/plugin setup and quoted comparison operators were being fixed. The initial browser-helper test selection and initial PATH-related installation failure also failed, as described above. These are not counted as passing runs. The final clean verification was rerun after the last application/configuration changes.

The only remaining messages in the browser logs are Node's harmless NO_COLOR/FORCE_COLOR warnings. Test servers were stopped; ports 31990 and 5199 were checked and had no listeners after completion. The backend HTTP suites use temporary databases and OS-assigned ports. The browser screenshot contains a real policy version, build ID and real analyzer findings.

## Acceptance criteria

All requested remediation gate checks passed:

- Alice reads her own document and is denied Bob's private document.
- Alice cannot change ownerId, overwrite restricted fields, or explicitly request a secret. List/detail/export do not leak restricted fields.
- Ordinary users are denied admin operations; anonymous and forged/expired sessions are rejected. Role inheritance, explicit denial and default denial are exercised.
- The dashboard compiles real source and shows real findings/graph artifacts.
- The playground issues actual requests and shows matching persisted decision traces.
- Failed compilation and invalid/tampered reloads preserve the active policy. Valid activation changes actual HTTP decisions; rollback restores the previous behavior.
- SQLite data, sessions, traces and active policy survive runtime restart.
- Frontend, backend and compiler build; compiled backend starts; production frontend serves and passes browser interaction tests.

No remediation acceptance criterion remains failed or blocked. The browser loading/error test uses explicitly labeled network fault injection; the compiler, authorization, findings and playground tests use the real services.

## Remaining limitations

- This is a single-process **local demo**, with publicly documented fixture passwords, loopback binding and in-memory rate counters. It is not a public/multi-tenant authentication service.
- The current DSL shares read/write field permissions; immutable document identifiers are enforced by the runtime. Separate read/write field syntax is not invented here.
- Compiler findings may be heuristic (including the existing unused-manager warning despite inherited permissions). Bounded verification is not universal proof. Results are shown without fabricating or suppressing them.
- The compiler's CommonJS artifact still has the legacy `javascript-esm` target label and FNV-based manifest hashes. The loader explicitly handles that compatibility contract and adds separate SHA-256 pins. Neither is publisher authentication.
- The generated-code VM is a compatibility mechanism, not a hostile-code sandbox. Compilation is an authenticated administrator operation; local filesystem integrity is trusted.
- An administrator can activate a policy that removes management permissions and locks out the management API. Keep the administrative rules while editing. The runtime deliberately does not bypass compiled policy to grant administrator access.
- No Milestone 8 benchmarks or universal security claims are included.

## Exact launch instructions

From the repository root, with Node 24+, CMake and a C++20 toolchain available:

```sh
npm ci
npm run build:compiler
npm run build:backend
npm run build:frontend
npm run db:init
```

In terminal one:

```sh
npm run start:backend
```

In terminal two:

```sh
npm run start:frontend
```

Open `http://127.0.0.1:5173`. Sign into the workspace with `admin` / `admin-demo`; select Alice in the playground to exercise ownership. Root `.env` supports the optional paths and port described in `.env.example`. No test server was left running.

To reproduce the full gate:

```sh
npx playwright install chromium
npm run verify:milestone7
```
