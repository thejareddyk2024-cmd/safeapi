# SafeAPI demonstration walkthrough

## 1. Introduce the project

**What to say:** “SafeAPI lets an administrator describe who can use an API, what actions they can perform, and which fields they can access. A compiler translates these rules into JavaScript middleware that enforces the policy on incoming requests.”

The compiler is written in C++. The dashboard uses React, the API server uses Express, and SQLite stores users, builds, templates and runtime records. The database is a local file on the computer running the backend.

The interface follows the supplied dashboard reference: a light navigation sidebar, blue selected items and buttons, a pale workspace, white cards, compact tables and contextual side panels.

## 2. Start and sign in

Open http://127.0.0.1:5173/ and sign in with **admin / admin-demo**. These are local demonstration credentials.

If the servers are stopped, use two PowerShell terminals from the project root. The current demonstration uses the existing local-demo database:

```powershell
# Terminal 1: API server
$env:DATABASE_PATH = Join-Path (Get-Location) 'build/local-demo.db'
$env:BUILDS_PATH = Join-Path (Get-Location) 'build/local-demo-builds'
npm run start:backend
```

```powershell
# Terminal 2: built dashboard
npm run start:frontend
```

The frontend is served on port 5173; its API requests are forwarded to port 3000. Refresh after a frontend rebuild. Draft edits are held in the current page session until compiled; templates and compiled builds are saved in the database.

## 3. APIs & rules: configure and enable a policy

**Purpose:** The main place to add API rules, edit permissions and enable a checked policy.

1. Show the cards for the existing API routes.
2. Select **Edit rules** on `/api/documents/:id`.
3. Explain the sign-in setting and request limit.
4. Explain each permission row: Allow/Block, action, condition and roles.
5. Open **Field permissions** to show which data fields each role can access.
6. Use **Save to draft** to prepare changes, or **Check & enable these rules** to compile the whole draft and activate it.

**What happens behind the page:** The form generates SafeAPI source text. Checking creates a new build. Only a valid build can be enabled. Enabling replaces the active policy snapshot used by subsequent API requests. Failed compilation leaves the running policy unchanged. Activation also checks that administrator management access remains available.

**What to say:** “The user edits a form, but the compiler still receives a real domain-specific language. A draft is separate from the running policy.”

Adding a policy route configures access to an endpoint; it does not implement that endpoint. The backend must provide the actual API and any resource-owner information required by ownership conditions.

## 4. Templates: reuse a set of rules

**Purpose:** Apply common permissions quickly and save custom configurations.

1. Open **Templates**.
2. Show **Members can read**, **Personal documents**, **Administrators only**, and **Demo guests can read**.
3. Select **Use for an API** to open the API form with that configuration.
4. Enter the desired API route, review permissions, then save or enable.
5. Return to Templates and use **Customize a copy** on a starter template.
6. Give the copy a name and description, adjust its rules, and select **Save template**.
7. Explain **Edit template** and how the saved template can be reused later.

**Behind the page:** Custom templates are stored in SQLite. Applying a template copies its configuration into the API draft. Editing a template later does not silently change previously applied API rules. Template role names must exist in the policy.

**What to say:** “Templates reduce repeated work. A team can define its own standard permissions and reuse them across APIs.”

## 5. Try a request: demonstrate contrasting outcomes

**Purpose:** Send a real request and understand the running policy's decision.

With the original demo ownership policy active:

1. Choose **alice**, with password **alice-demo**.
2. Choose **Alice’s document**, then **Send request**. Expect HTTP 200.
3. Choose **Bob’s document**, then send again. Expect HTTP 403.
4. Show **Why this happened** and the **Recent decisions** table.

These outcomes depend on the active rules. If you have changed them, restore the intended demo policy before presenting this example.

For a rule-change demonstration:

1. Edit the `/api/documents/:id` rule allowing User to read their own resource.
2. Change that row from **Allow** to **Block** and enable the policy.
3. Send Alice's request for her own document again. The matching block now denies it.
4. Use **Restore previous rules → Restore previous version** on APIs & rules to return to the prior active build.

**Behind the page:** The server authenticates the selected demo account, loads the resource context, runs compiled access and field checks, and records a request trace. A matching deny rule overrides permission. Unmatched requests are denied. Roles can inherit permissions, so blocking User can also affect roles inheriting User.

The request form shows readable field names and text values for updates. Authentication and endpoint behavior are also enforced by the backend, independently of policy rules.

## 6. Compiler: explain the full compilation pipeline

Select **Compiler**, then **Check current draft**.

| Stage | What it does | How to explain it |
| --- | --- | --- |
| Lexical analysis | Converts characters into tokens | Recognizes keywords, identifiers, punctuation and values. |
| Parsing | Checks syntax and builds an AST | Determines how tokens form declarations, rules and expressions. |
| Semantic analysis | Checks names, references and types | A grammatically valid rule must also make sense. |
| Intermediate representation | Lowers the AST into typed policy instructions | Creates a structure suitable for analysis and code generation. |
| Analysis and optimization | Examines rule interactions and transforms IR | Finds policy issues and simplifies supported patterns. |
| Code generation | Emits executable JavaScript | Produces middleware used by the API server. |

Show security findings, bounded verification results, rule counts, role inheritance, and the policy relationship graph. The advanced sections expose editable policy source and generated JavaScript for the compiler-design presentation.

Bounded verification explores a limited set of inputs. “No counterexample found” is not a proof that every possible request is secure. Optimization may leave the number of rules unchanged.

## 7. Compiler stages: inspect intermediate states

The page now includes six numbered stage tabs matching the Compiler page. Select a rule or declaration, then use Next stage to present lexical analysis, parsing, semantic analysis, intermediate representation, analysis and optimization, and code generation. Evidence is integrated into the six stages: token search belongs to Lexical analysis; parser trace, syntax outline and decision table belong to Parsing; the before/after IR comparison belongs to Analysis & optimization. Semantic success is reported at build level; individual semantic checks are not captured as an execution trace. IR and generated access rules are filtered through compiler source mappings. Shared declarations and unmapped output are explicitly identified as whole-policy context.

**Purpose:** Make the compiler's internal front-end work visible, with filters and step controls.

Open **Compiler stages**. It inspects the last loaded or checked build. If your draft has changed, select **Check draft & inspect** to create updated results. The page clearly identifies the inspected build and whether it matches the draft.

### A. Filter by a rule or declaration

Choose an **Access rule** from **Filter by rule or declaration**, preferably an ownership rule containing `IF resource.ownerId == request.user.id`. The source panel shows the selected statement. Front-end views use its source-line range; boundary events on those lines can also be included.

### B. Tokens

Select **1. Lexical analysis**. Show the token kind, value, index and line/column. Search for `ROLE` or `IDENTIFIER`.

**What to say:** “The lexer skips whitespace and comments. An API path is assembled from multiple tokens; it is not treated as one token.”

The token count includes the end-of-file token. Indices start at zero. Source line and column numbers start at one.

### C. Parser trace

Select **2. Parsing → Parser trace** and use **First**, **Next**, **Previous**, and **Last**.

Explain these real events:

- **Enter:** a parsing function is called.
- **Consume:** the parser advances over the current token.
- **Return:** a parsing function exits. This alone does not establish successful parsing.
- **Expected …:** the parser could not find a required token.

The table shows the routine, lookahead token, source position and nesting depth. Event numbers retain their positions in the complete trace. The page displays a window around the selected event. Trace capture is capped at 20,000 events, with a visible notice if truncated.

**What to say:** “These steps are recorded inside the C++ parser. Selecting a rule lets us focus on the work needed to recognize that statement.”

### D. Syntax tree

Select **2. Parsing → Syntax tree**. Show **Program → statements**, their actual AST node kinds, source spans and corresponding source text.

This is a top-level statement outline, not a full expression-tree rendering. Nested expression processing is visible through parser calls and the IR.

### E. Decision table

Select **2. Parsing → Decision table**.

**Important explanation:** SafeAPI uses a hand-written **recursive-descent parser**. It does not use SLR, so it has no SLR ACTION/GOTO parse table. This view documents the implemented lookahead-to-function decisions. It is a reference table; the Parser trace is the recorded execution.

Examples:

- `ROLE` selects `parse_role`.
- `API` selects `parse_endpoint`.
- `ALLOW`/`DENY` selects rule-or-field parsing; `FIELD` selects the field-permission branch.
- Expressions use nested precedence functions: OR, AND, comparison, unary NOT, primary.

**What to say:** “The parser chooses functions using lookahead. Its function-call nesting serves the role of a parsing stack. An SLR parser would instead use LR states and an ACTION/GOTO table.”

### F. IR comparison

Select **5. Analysis & optimization**. In the prepared demo policy, the real C++ deduplication pass reduces access rules from **16 to 12**. Four exact duplicate rules on existing routes are intentionally included in `examples/runtime-demo.safe`; the optimizer removes the repeated instructions while preserving authorization decisions. The six API route declarations stay unchanged. The page lists the removed rule shapes as evidence of what the pass did. Fields are displayed as labelled values rather than raw JSON.

This view shows the entire build. The statement filter does not constrain IR because transformations may merge rules. Failed front-end builds have no generated IR.

### Where these results come from

The authenticated backend invokes the C++ compiler with `--inspect-front-end` on the saved build's source. It checks that the source file matches the database copy. The compiler returns lexer tokens, actual parser events and AST statement spans. Inspection reruns only lexing and parsing; it does not activate a policy. IR comes from the saved compilation artifacts.

## 8. Demonstrate an error safely

1. In Compiler, expand **Advanced: edit policy source**.
2. Save your source elsewhere if you want to keep uncompiled edits.
3. Replace the draft with `INVALID POLICY` and select **Check current draft**.
4. Show the diagnostics and explain why activation is unavailable.
5. Open Compiler stages to view lexer/parser results for that failed build.
6. Return to APIs & rules and select **Load running rules** to discard the invalid draft.

**What to say:** “An invalid candidate is recorded for diagnosis, but it does not replace the active policy.”

The error count on Compiler stages covers lexing/parsing only. A policy can have zero front-end errors and still fail semantic analysis or a later stage; the Compiler page carries those diagnostics.

## 9. Suggested presentation order (10–12 minutes)

1. Problem and architecture — 1 minute.
2. API rule forms — 2 minutes.
3. Built-in and custom templates — 1 minute.
4. Allowed versus blocked requests — 2 minutes.
5. Compiler overview — 1 minute.
6. Filtered tokens, trace, syntax outline and decision table — 3 minutes.
7. IR comparison and safe failure — 1–2 minutes.

Close with: “SafeAPI connects a compiler-design pipeline to an observable application: users author rules, inspect their compilation, enable a valid build, and see those rules enforce real requests.”

## 10. Rebuilding this checkout

The original `build/CMakeCache.txt` came from another computer. The new compiler was built in `build/inspection-build` and copied to the existing runtime location `build/compiler/safeapi.exe`. To rebuild with the locally installed CMake/MinGW toolchain:

```powershell
$env:PATH = 'C:\Program Files\CMake\bin;C:\Program Files\CodeBlocks\MinGW\bin;' + $env:PATH
$catchSource = Join-Path (Get-Location) 'build/_deps/catch2-src'
cmake -S . -B build/inspection-build -G 'MinGW Makefiles' "-DFETCHCONTENT_SOURCE_DIR_CATCH2=$catchSource"
cmake --build build/inspection-build --target safeapi -j 4
Copy-Item -LiteralPath build/inspection-build/compiler/safeapi.exe -Destination build/compiler/safeapi.exe
npm run build:backend
npm run build:frontend
```

Restart the backend after rebuilding it and refresh the browser after rebuilding the frontend. The local Catch2 source is only used to satisfy CMake configuration here; this command builds the compiler target and does not run tests.


## Attack simulator demonstration

Open Attack simulator after loading or checking a valid policy. Choose `/api/documents/:id`, select all three expected protections, and run the simulation. The engine generates 5 anonymous method cases, 4 guest-write cases, and 3 cross-owner cases. Each is evaluated directly by the integrity-checked compiled authorization function, without sending HTTP requests or touching resources.

For a contrast, change the user GET rule from “Only their own resource” to “Any matching request” in APIs & rules. Save to draft and check it. Run the simulator on this candidate without enabling it: the cross-owner GET should now violate your ownership expectation. Restore the ownership condition, check again, and rerun. Choose Load running rules to discard the demonstration draft.

A violation is a mismatch against a user-selected expectation, not an automatically proven vulnerability. The report identifies the target build, scenario, expected protection, actual decision, reason and matched rule. Public APIs may intentionally allow anonymous access; shared resources may intentionally allow cross-owner reads. Select expectations accordingly.

Scope: deterministic synthetic authorization scenarios for declared routes. Wildcards and parameters receive representative values. This prototype does not test field filtering, rate limits, live endpoint behavior, every path value or attacks against external services. No violations means only that the generated scenarios passed. The feature extends the existing bounded verification with an interactive, expectation-driven demonstration.


## Removing an API from the policy

Select Delete API on an editable API card. It removes that route's declaration, direct access rules and field rules from the draft. Undo deletion restores the draft immediately before that deletion while no later source edits have been made. Check and enable to publish the removal. This does not remove the actual backend endpoint or its data; other matching wildcard rules may still authorize it. Dashboard management routes are protected. Advanced source that cannot be safely handled by the form must be edited in Compiler → Policy source.


## Central Login tab

All credential entry is on Login. Sign in to the workspace once; the session is kept in this browser tab across page changes and refreshes until expiry or sign-out. Passwords are not saved. To run requests as Alice, Bob or another demo user, sign in using Request demo account on Login, then select that identity on Try a request. Demo account sessions are held in page memory and must be signed in again after refresh. Anonymous requests need no login. The workspace account remains separate from the selected request identity.
