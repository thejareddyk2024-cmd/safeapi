# API reference

Default base URL: `http://127.0.0.1:3000`. JSON bodies use `Content-Type: application/json`. Protected requests require `Authorization: Bearer <token>`. `X-Request-Id` correlates persisted outcomes; protected requests also return `X-Policy-Id`. Errors use `{ "error": "...", "requestId": "..." }` except health's availability response. Default-policy behavior is listed below; activated policies can change authorization.

| Method and path | Input/result | Expected statuses |
| --- | --- | --- |
| GET `/api/health` | status, database, active policy ID | 200 or 503 |
| GET `/api/auth/identities` | public demo usernames and mode | 200 |
| POST `/api/auth/login` | `{username,password}` → token, expiry, username, DB role | 200; 400 malformed, 401 invalid, 429 throttled |
| GET `/api/profile` | trusted userId, role, authenticated | 200/401/403 |
| GET `/api/documents` | `{documents:[...]}` filtered per document and field | 200/401/403 |
| GET `/api/documents/:id` | projected document; optional `?fields=id,title` | 200/401/403/404; invalid fields syntax 400 |
| GET `/api/documents/:id/export` | projected JSON attachment | same authorization as above |
| PATCH `/api/documents/:id` | nonempty object; title/content/secret string values up to 10,000 chars | 200/400/401/403/404 |
| DELETE `/api/documents/:id` | no response body | 204/401/403/404 |
| GET `/api/admin/documents` | per-document authorized/projected list | 200/401/403 |
| GET `/api/admin/audit` | latest 200 persisted events | 200/401/403 |
| GET `/api/admin/traces` | latest 200 persisted traces | 200/401/403 |
| GET `/api/trace/:id` | caller's own trace only | 200/401/403/404 |
| GET `/api/admin/policy` | active, previous, version, latest build summary | 200/401/403 |
| GET `/api/admin/builds/:id` | build/source/diagnostics and nine artifacts for valid build | 200/401/403/409 |
| POST `/api/admin/compile` | `{source}` up to 100 KB → ok,id,diagnostics,activeChanged:false | 201 valid, 422 failed; 400/401/403 |
| POST `/api/admin/policy/reload` | `{buildId}` → policy status | 200/400/401/403/409 |
| POST `/api/admin/policy/rollback` | previous build revalidated → status | 200/401/403/409 |

JSON body limit is 128 KB (413). Malformed JSON is 400. Database loss is 503; other unexpected failures return a generic 500. Simultaneous compile requests can receive a generic 500 when the compiler is busy. Policy rate limits return 429 with Retry-After. Missing documents may yield 403 before 404 if the caller cannot satisfy ownership. An unknown protected route normally hits default denial (403); an allowed but unimplemented route is 404. `/health` redirects to `/api/health`.

An admin-only default policy does not imply immutable admin access: changing the compiled management grant changes access. Restricted field reads explicitly requested are 403; implicit responses omit those fields. An immutable `id` or `ownerId` write is always 403. The [demo script](../scripts/demo.cjs) executes these calls with temporary storage and asserts the expected statuses without saving tokens.
