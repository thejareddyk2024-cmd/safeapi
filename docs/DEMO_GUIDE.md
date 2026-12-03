# Faculty demonstration: 8–12 minutes

Prerequisites: follow [testing setup](TESTING.md), then run `npm run demo` and `npm run benchmark`. The demo uses a temporary SQLite DB, a real compiler and an OS-assigned HTTP port, asserts statuses, writes artifacts/results under `build/demo`, stops the server and deletes temporary storage. Repeating it is safe for existing demo data. Expected outcomes below are instructions; actual observed outcomes are stored in `build/demo/observations.json` and the release report.

For the dashboard, run `npm run db:init`, `npm run start:backend` and, in another terminal, `npm run start:frontend`. Open `http://127.0.0.1:5173` and sign in as `admin` / `admin-demo`. The playground defaults to Alice; her password is `alice-demo`.

| Time | Action | Expected evidence |
| --- | --- | --- |
| 0–1 min | Explain source → IR → graph → middleware → HTTP flow | Architecture and trust boundaries |
| 1–2 min | Run `npm run demo`; inspect `build/demo/tokens.txt`, `parser.txt`, `artifacts.json` | Actual lexer tokens, AST count, typed IR and generated bundle |
| 2–3 min | Dashboard Policy editor: load active source, Compile policy; open Security analysis and Graph & IR | HTTP 201 candidate, real findings, searchable/selectable graph, original/optimized IR |
| 3–4 min | Compile the source below; open Verification; do not activate | CounterexampleFound with guest POST /data; current policy unchanged |
| 4–6 min | Playground Alice GET own document, Bob's document, PATCH secret | 200, 403, 403 respectively; correlated decision IDs |
| 6–8 min | Reload active source in editor, append denial below, compile, then Activate loaded build | Compile 201, activate 200, Alice own GET now 403 |
| 8–9 min | Compile `INVALID POLICY`; inspect operations, then Roll back | Compile 422, candidate cannot activate; prior active denial remains; rollback 200 restores Alice 200 |
| 9–10 min | Audit & traces: Load audit & traces | Real persisted request/activation/rollback events and provenance |
| 10–11 min | Open `build/benchmarks/REPORT.md` and raw JSON | Measured trial counts, environment, latency, sizes; state verification and throughput limitations |

Counterexample input (also [saved as an example](../examples/demo-counterexample.safe)):

```text
VERSION "1.0"
ROLE guest
ALLOW POST /data ROLE guest
```

Append to the original runtime policy for activation:

```text
DENY GET /api/documents/:id ROLE user
```

Playground requests: `GET /api/documents/alice-private` → 200; `GET /api/documents/bob-private` → 403; `PATCH /api/documents/alice-private` with `{"secret":"blocked"}` → 403. The scripted demo also submits the failed candidate ID to `POST /api/admin/policy/reload`, expects 409, asserts the last-known-good ID, rolls back and checks restored HTTP access. See [the executable sequence](../scripts/demo.cjs) for exact JSON bodies and assertions.

Recovery: compile alone never changes enforcement. Use Roll back after the deliberate denial; keep the `/api/admin/*` grant. If management is accidentally removed, stop the backend and restore a known-good database **and its matching build directory** from backup, or use fresh absolute `DATABASE_PATH` and `BUILDS_PATH` values in the backend terminal for a new seeded demonstration. Do not delete existing data. A missing compiler/build calls for `npm run build:all`; a corrupted active bundle requires restoring trusted artifacts, not bypassing validation. A 429 means wait for the configured minute window. Use a fresh demo session when previous browser edits have changed policy state.
