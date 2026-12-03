# SafeAPI: compiler, local API runtime and security dashboard

SafeAPI compiles security policies with a C++20 compiler and enforces the generated JavaScript in a real Express API. The React dashboard compiles source, displays compiler artifacts, sends real HTTP requests, and retrieves persisted decisions from SQLite.

Authors: Kushal Bhogi, K Theja Reddy, PINJARI Ganesh.

Milestone 8: [release audit and actual results](MILESTONE_8_REPORT.md), [architecture](docs/ARCHITECTURE.md), [compiler](docs/COMPILER_DESIGN.md), [implemented language](docs/LANGUAGE_SPEC.md), [security model](docs/SECURITY_MODEL.md), [threat model](docs/THREAT_MODEL.md), [algorithms](docs/ALGORITHMS.md), [API reference](docs/API_REFERENCE.md), [testing](docs/TESTING.md), [benchmarks](docs/BENCHMARKS.md), [faculty demo](docs/DEMO_GUIDE.md), and [research limitations](docs/RESEARCH_AND_LIMITATIONS.md).

After installing the prerequisites below, use `npm run verify:milestone8` for the full correctness gate and `npm run verify:milestone8:clean` for a fresh source-copy install/build. Run `npm run benchmark` separately to produce real raw measurements and a report. `npm run demo` executes the isolated faculty HTTP demonstration and saves observed results and artifacts. This supplied folder has no Git metadata, so source-copy verification does not establish a clean Git checkout.

## Requirements

- Node.js **24+** (the runtime uses built-in `node:sqlite`) and npm.
- CMake 3.20+ and a C++20 toolchain with `std::format` support. This checkout was tested with GCC 14.2 / MinGW.
- Git/network access for CMake's pinned Catch2 dependency and npm installation.
- Chromium for browser tests: install with the command below.

## Clean checkout setup

Run from the repository root:

```sh
npm ci
npm run build:compiler
npm run build:backend
npm run build:frontend
npm run db:init
npx playwright install chromium
```

`npm ci` installs the workspaces using the committed root lockfile. Vite and the React plugin are also declared as shared root build tools so their executables and config imports resolve consistently on Windows. Do not install from the obsolete `runtime/package.json`. Normal dependency setup is required; `--ignore-scripts` is not the documented install procedure. npm versions with script approval support use the root `allowScripts` entry for esbuild.

The compiler wrapper uses CMake and the existing build configuration. On Windows it also discovers the conventional CMake and CodeBlocks/MinGW installation paths. Otherwise put your toolchain on PATH or configure CMake yourself. `SAFEAPI_COMPILER` can point to an executable at a different location.

Start in two terminals, from the root:

```sh
npm run start:backend
npm run start:frontend
```

Open **http://127.0.0.1:5173**. The backend binds to **127.0.0.1:3000**. The frontend proxies `/api` to the backend. For development, use `npm run dev:backend` and `npm run dev:frontend`. The production preview serves the actual frontend build.

## Local demo authentication

This is a deliberately local demo, not a public authentication service. The deterministic credentials below are public fixtures. Keep the backend bound to loopback.

| Username | Password | Database role | Seeded document |
| --- | --- | --- | --- |
| guest | guest-demo | guest | none |
| alice | alice-demo | user | alice-private |
| bob | bob-demo | user | bob-private |
| manager | manager-demo | manager, inherits user | manager-private |
| admin | admin-demo | admin, inherits manager | may access all documents |

Sign into the workspace as Admin. The playground has a separate identity selector and verifies that account's password. The server hashes passwords with scrypt, issues random opaque bearer sessions, stores only token hashes, and checks one-hour expiration. Roles always come from SQLite. No `role`, `userId`, or ownership claim in a request body is used as an identity.

Examples:

1. Playground: Alice, GET `/api/documents/alice-private` → 200, permitted fields only.
2. Alice, GET `/api/documents/bob-private` → 403.
3. Alice, GET `/api/documents/alice-private?fields=secret` → 403.
4. Alice, PATCH her document with `{"title":"Revised"}` → 200.
5. Alice, PATCH with `{"ownerId":"alice"}` or `{"secret":"x"}` → 403.
6. Alice, GET `/api/admin/documents` → 403; Admin → 200.
7. Compile `INVALID POLICY` → a failed build, active policy unchanged.

## Runtime and policy contract

The default source is `examples/runtime-demo.safe`. Startup compiles it only when there is no persisted active policy. Migration 002 creates demo users/roles, documents, sessions, policy builds, findings, policy state, audit events and traces. Seeding is idempotent and does not restore deleted documents on restart. The legacy migration and old runtimes are retained but are not the current application entry points.

The backend invokes the real compiler without a shell:

```sh
safeapi source.safe -f js --output-dir build-directory
safeapi source.safe --ir-only --no-optimize -f ir
safeapi source.safe -f verify
```

The compiler's seven generated artifacts are retained; the runtime adds `policy.original-ir.json` and `policy.verification.json` using the real CLI outputs. Failed compilation diagnostics come from the compiler's stderr; they are not invented JSON diagnostics.

Each build has a unique directory. The loader parses JSON, checks supported manifest versions, validates all compiler artifact hashes, verifies runtime SHA-256 digests pinned in SQLite, and checks generated exports/default-deny before activation. The legacy compiler labels its CommonJS output target `javascript-esm`; the adapter intentionally supports that existing format. Its manifest uses expanded FNV-1a integrity values, **not SHA-256**. The adapter reproduces that format exactly and adds separate SHA-256 pins; neither establishes publisher authenticity. Only server-created build IDs can be activated. Arbitrary uploaded middleware or paths cannot be loaded through the API.

Compilation creates a candidate without changing enforcement. Activation validates first, commits policy history/state, and swaps one immutable request snapshot synchronously. Each in-flight request retains its original snapshot. Invalid compilation, malformed or modified bundles, and failed reloads leave the active policy unchanged. Rollback revalidates the previous build. A corrupted active bundle on startup causes startup to fail closed.

Generated `createSafeAPIMiddleware` receives a verified identity and the document loaded from SQLite. The generated evaluator also filters list items; `safeapi_authorizeFields` projects list/detail/export responses and validates update keys. Document IDs and ownership are immutable database identities, independent of policy grants. The current DSL shares field permissions between reads and writes; it does not define separate read/write field syntax. The demo does not grant users sensitive fields. Configured rate limits are read from the compiled IR and enforced per policy/principal/endpoint in memory.

Every API response includes `X-Request-Id`. Protected routes also include `X-Policy-Id`. Persisted traces include the final HTTP outcome, principal, reason, policy build ID, matched rule and source coordinates when supplied by the generated middleware. Field, authentication and rate-limit failures override the final reason. No tokens, passwords or document contents are logged. The playground correlates its actual response ID to its persisted trace.

## Endpoints

Public: `GET /api/health`, `GET /api/auth/identities`, `POST /api/auth/login`.

Policy-protected:

- `GET /api/profile`
- `GET /api/documents`, `GET /api/documents/:id`
- `PATCH /api/documents/:id`, `DELETE /api/documents/:id`
- `GET /api/documents/:id/export`
- `GET /api/admin/documents`, `/api/admin/audit`, `/api/admin/traces`
- `GET /api/admin/policy`, `/api/admin/builds/:id`
- `POST /api/admin/compile` with `{ "source": "..." }`
- `POST /api/admin/policy/reload` with `{ "buildId": "..." }`
- `POST /api/admin/policy/rollback`
- `GET /api/trace/:id` (only the caller's own trace)

The default policy grants `/api/admin/*` only to Admin. Activation and rollback now reject policies that block the demo Admin account from required management routes. Preserve management rules when editing. `/health` redirects to the canonical API health endpoint for compatibility; the old in-memory policy posting API is intentionally removed.

## Dashboard

The dashboard has four pages: APIs & rules, Templates, Try a request, and Compiler. Form-based rule editing and database-backed personal templates generate policy source for the real compiler. Responses, compiler artifacts and decisions appear as readable summaries and tables. Compilation and activation remain separate; the Check & enable action performs both in sequence. See [the rules workspace guide](docs/RULES_WORKSPACE.md) for the workflow and limits.

## Tests and acceptance

```sh
npm run test:compiler
npm run test:milestone6
npm run test:backend
npm run build:frontend
npm run test:frontend
```

Backend tests start real HTTP servers on OS-assigned ports, use temporary SQLite databases, invoke the C++ compiler, and execute generated middleware. They cover authentication, ownership, field restrictions, admin/default/explicit denial, actual artifacts, tampering, activation, rollback, rate limits, and restart persistence.

Browser tests use Playwright against the production frontend build and a real isolated backend on ports 5199 and 31990. They compile policies, activate/rollback, exercise the playground, inspect findings/graphs/traces, and verify failed compilation preservation. A separate UI error test explicitly injects a network failure; those injected results are never presented as backend behavior. Playwright owns and stops its servers. Install Chromium before running these tests.

`npm run test:all` runs the C++, Milestone 6 Node, backend and frontend tests (builds the frontend first). The database can also be initialized with `npm run db:init`. No test script is a placeholder.

`npm run verify:milestone7` runs the clean-install acceptance sequence, including builds, compiler help/version, all suites, temporary database initialization, and an actual server-entry-point smoke test. It records commands, exit codes and output in `build/m7-acceptance/`. Install the Playwright browser first.

## Configuration and limits

See `.env.example`. `DATABASE_PATH`, `BUILDS_PATH` and `SAFEAPI_COMPILER` should be absolute paths if overridden. Default storage is `runtime/backend/data/`; do not commit it. `PORT` changes the backend port. Set `SAFEAPI_BACKEND_URL` for the Vite proxy when using a different API port. `.env` should contain local configuration only.

Node's SQLite API may emit an experimental warning on some Node 24 versions. The demo uses synchronous SQLite queries and single-process rate limits. It is not a multi-process production deployment. Compiler analysis includes heuristics, and verification is bounded, not a universal proof. The generated-code VM is a compatibility loader, not a hostile-code security sandbox; compilation is an authenticated administrator operation. Host filesystem access remains trusted. Original Milestone 1–6 reports are historical snapshots, not evidence for this runtime's acceptance. See `MILESTONE_7_REMEDIATION_REPORT.md` for actual verification results.

