# Threat model and review

Assets are document content, ownership, active policy integrity, credentials/sessions, and audit evidence. Untrusted inputs are HTTP bodies/URLs/headers and policy source supplied through authenticated management. Trusted components are the local host, compiler executable, generated-code pipeline, SQLite files, build directory, and operator. The service binds to loopback. Public demo credentials mean anyone with access to this local service can obtain its demo administrator identity.

| Threat | Implemented safeguard and verification | Residual limit |
| --- | --- | --- |
| Forged role, token or owner | SQLite identity lookup; expiry; immutable owner; HTTP regression tests | Demo credentials are public; no external identity provider |
| Cross-user reads or writes | Generated ownership conditions and field rules; list/detail/export/update tests | Author can intentionally grant broader access |
| Default/explicit denial bypass | Deny-first generated evaluation and executable test matrix | Differential coverage is finite |
| Candidate tampering or failed reload | FNV contract checks plus SHA-256 DB pins; validate before swap; corruption tests | No publisher signatures; filesystem and DB trusted together |
| Malformed source/payload | Parser diagnostics/depth guards, seeded fuzz corpus, compiler timeout, JSON/body limits | Fuzzing is not exhaustive; no host-wide resource quota |
| Compiler/storage outage | Fail candidate, preserve active snapshot; restart fails closed; recovery tests | Persistent artifacts are required for restart |
| Database outage | 503 availability behavior; guarded post-response audit write | Audit may be lost after a response; no external durable log |
| Sensitive error details | Generic API storage/compiler-unavailable errors and sanitization tests | Authenticated compiler diagnostics expose source details; operator startup logs may contain local paths |
| Resource exhaustion | 128 KB JSON, 100 KB policy, compiler timeout, login/rule counters | Sync SQLite, no multi-process limits, unbounded historical build/audit retention |

The resumed review reproduced and fixed an uncaught audit exception on closed-database requests and a compilation lock retained after build-directory write failure. Regression logs are recorded in the final report. Existing tests exercise credential failures, missing/tampered artifacts, restart and field projections. No tests establish security against a malicious local administrator or prove every language expression equivalent.

Review committed configuration before distribution: `.env.example` contains configuration and documented demo fixtures, while `.env`, local databases and build directories are ignored. This supplied folder has no Git metadata, so a committed-secret/history audit and true clean Git checkout cannot be certified here. See [limitations](RESEARCH_AND_LIMITATIONS.md) and [testing](TESTING.md).
