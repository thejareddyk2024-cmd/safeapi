# Architecture

SafeAPI is a local, single-process policy compiler demonstration. The supported entry points are the C++ executable in `build/compiler`, `runtime/backend/src/server.ts`, and the React application in `runtime/frontend/src/App.tsx`. The Python compiler and older `runtime/` applications are historical implementations, not the acceptance target.

```mermaid
flowchart LR
  Editor[React editor] --> API[Express management API]
  API --> Compiler[C++ compiler subprocess]
  Compiler --> Bundle[Immutable candidate artifacts]
  Bundle --> Loader[Hash and contract validation]
  Loader --> Active[Active policy snapshot]
  Client[HTTP request] --> Session[SQLite session and identity]
  Session --> Resource[SQLite document]
  Resource --> Active
  Active --> Fields[Field projection or write validation]
  Fields --> Response[HTTP response]
  Response --> Audit[SQLite traces and audit]
```

`database.ts` applies migrations and seeds five public demo identities and three documents. Sessions contain token hashes, user references and expiration. Roles and ownership come from database records. The backend uses Node's built-in synchronous SQLite API. Migrations run on open; seeding is idempotent. Each request captures a policy snapshot before authorization. Lists additionally authorize each document and project its fields.

`PolicyService` executes the compiler without a shell, with a 30-second timeout and 8 MB output limit. Each candidate has a UUID directory and persisted status/source/diagnostics/digests. Successful compilation does not activate it. Activation validates artifacts, commits active/previous IDs and an audit event in one database transaction, then swaps the in-memory snapshot synchronously. Rollback revalidates the previous build. Startup reloads the persisted active bundle, failing if it is invalid. It only bootstraps the default policy when no active state exists.

Vite development and production preview proxy `/api` to the backend. Browser tests serve the production build and an isolated real backend. The dashboard displays returned artifacts, verification and request traces. It never calculates synthetic findings or performance numbers. See [compiler design](COMPILER_DESIGN.md), [API contract](API_REFERENCE.md) and [security boundaries](SECURITY_MODEL.md).
