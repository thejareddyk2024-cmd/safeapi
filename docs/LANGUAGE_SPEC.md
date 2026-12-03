# Implemented language profile

The historical [language specification](../language/LANGUAGE_SPEC.md) and [grammar](../language/grammar.ebnf) describe the language design. Some features in that specification are aspirational. This implementation profile and executable [runtime example](../examples/runtime-demo.safe) define what the current demonstration exercises.

```text
VERSION "1.0"
ROLE user
ROLE admin EXTENDS user
API /documents/:id { REQUIRE AUTHENTICATION }
ALLOW GET /documents/:id ROLE user IF resource.ownerId == request.user.id
DENY DELETE /documents/:id ROLE user
ALLOW FIELD id, title ON /documents/:id FOR ROLE user
DENY FIELD ownerId ON /documents/:id FOR ROLE user
```

Roles inherit parent permissions transitively. Rules specify HTTP method (or `*`), route, role and optional `IF` expression. Explicit matching denials override allows; no match denies. Inherited denials also apply to descendants. Routes support named parameters and wildcard patterns. Use conventional `/prefix/*` forms; do not infer regex semantics from arbitrary patterns.

Conditions support comparisons, `AND`, `OR`, `NOT`, parentheses and `hasRole`. Prefer explicit comparisons such as `resource.ownerId == request.user.id`. Request identity, resource and parameter attributes must be supplied by trusted adapters. Missing comparison operands evaluate false, including `!=`; ordered comparisons require finite decimal numbers. The reference interpreter stores attributes as strings; generated JavaScript accepts adapter values. Bare-value truthiness and arbitrary complex expression types are not comprehensively proven equivalent. The seeded equivalence corpus covers comparisons joined by AND/OR, not the entire language.

Resource fields may declare types and constraints, including ownership/visibility metadata. These declarations do not create database tables or automatically validate all API payloads. Runtime document schema, immutable IDs/owners, payload limits and accepted write keys are enforced separately. Field allow/deny rules govern projection and writes; there is no separate read/write field permission syntax. API blocks support `REQUIRE AUTHENTICATION`, `DESCRIPTION`, and `RATE_LIMIT 60 PER MINUTE`; rate enforcement is a runtime responsibility.

`IMPORT` is parsed and its path is validated, but the current CLI does not link imported source files. Keep executable demo policies self-contained. `INVARIANT` and built-in verification properties operate within the sampled model described in [algorithms](ALGORITHMS.md). A valid policy can contain a security violation; successful compilation does not certify security. [demo-counterexample.safe](../examples/demo-counterexample.safe) intentionally grants guest writes and is for verification, not activation.
