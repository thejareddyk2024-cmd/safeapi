# API rules workspace

The dashboard now has four pages:

- **APIs & rules**: inspect routes, edit access rules with forms, add roles, save drafts, compile, enable a checked build, or restore previous rules.
- **Templates**: use four starter templates or create and edit templates saved in SQLite. Applying a template copies its settings; later template edits do not change existing API policies.
- **Try a request**: select a demo account, send real requests, enter update fields through a form, and read responses and persisted decisions without raw JSON.
- **Compiler**: inspect the compilation stages, actual findings, bounded verification results, readable intermediate representation, role inheritance, graph, policy source and generated JavaScript.

## Typical workflow

1. Sign in as the local demo Admin.
2. Choose **Add API rules**, enter a route, and select a template. Existing routes can be edited from their cards.
3. Adjust actions, roles, ownership, rate limits and field permissions.
4. **Save to draft** for review, or **Check & enable these rules** to compile and activate the entire draft.
5. Use **Try a request** to see the active policy's decisions.

Adding rules does not implement a new backend route or connect an external service. The running demo supports the document/profile/admin endpoints described in API_REFERENCE.md. Ownership requires a trusted resource adapter; the demo supplies ownership for individual documents. Its API requires a session independently of the policy's authentication setting.

Advanced conditions outside the form's supported ownership condition remain editable under **Compiler → Advanced: edit policy source**. The form refuses to replace unsupported conditions. Template roles must exist in the policy before a template can be applied. New policy roles do not create or modify user accounts.

Activations and rollbacks are rejected if the candidate denies the demo Admin account access to required management routes, including template storage. This check evaluates concrete management requests; it is not a general proof about arbitrary conditional policies. Runtime policy enforcement remains enabled on management APIs.

## Storage and API

The `rule_templates` table is created idempotently when the backend opens its database. `GET /api/admin/templates` lists templates. `POST /api/admin/templates` creates a template with name, description and structured config; supplying an existing id updates it. These operations use normal authenticated policy enforcement. Configuration is validated before writing and audit events record creates and updates. Starter templates ship with the frontend; personal templates persist in the project database.

## Checks

`node scripts/test-rule-builder.cjs` verifies round trips, preservation of existing rules, rejection of unsupported edits and acceptance of starter templates by the actual compiler. `npm run test:backend` includes template validation, authorization and restart persistence tests. `npm run build:frontend` and `npm run test:frontend` build and exercise the new workflow with an isolated database and real compiler.

Older milestone reports and demonstrations describe the previous ten-page UI. They remain historical records.
