# SafeAPI Language Specification

**Version:** 1.0.0  
**Date:** 2026-10-11  
**Status:** Formal Specification

---

## Table of Contents

1. [Overview](#overview)
2. [Lexical Structure](#lexical-structure)
3. [Type System](#type-system)
4. [Policy Model](#policy-model)
5. [Language Constructs](#language-constructs)
6. [Semantics](#semantics)
7. [Error Handling](#error-handling)
8. [Evaluation Model](#evaluation-model)
9. [Future Extensions](#future-extensions)

---

## 1. Overview

### 1.1 Purpose

SafeAPI is a domain-specific language for declarative API security policy specification. It enables centralized definition, static verification, and automated enforcement of authentication, authorization, and access control rules.

### 1.2 Design Principles

1. **Fail-Closed**: Default deny-all behavior. Unmatched requests are rejected.
2. **Explicit Denial**: DENY rules always override ALLOW rules.
3. **Static Verification**: Policies are validated at compile-time.
4. **Declarative**: Policies describe what is allowed, not how to enforce it.
5. **Composable**: Policies can be split across files and imported.

### 1.3 Security Model

SafeAPI implements a **deny-overrides** policy combination algorithm:

1. If any DENY rule matches, the request is denied.
2. If any ALLOW rule matches and no DENY rules match, the request is allowed.
3. If no rules match, the request is denied (default-deny).

This ensures that explicit denials cannot be circumvented and that missing policy configurations fail safely.

---

## 2. Lexical Structure

### 2.1 Character Set

SafeAPI source files use UTF-8 encoding.

### 2.2 Keywords

Keywords are **case-sensitive** and **reserved**:

```
ALLOW         AND           API           BOOLEAN
CAN           DATE          DAY           DENY
DESCRIPTION   EXTENDS       EXPECT        FALSE
FIELD         FOR           HEAD          HOUR
IF            IMPORT        INVARIANT     MINUTE
NOT           NULL          NUMBER        OBJECT
ON            OPERATIONS    OPTIONS       OR
OWNER         PATCH         PER           PERMISSIONS
POLICY        POST          PUT           RATE_LIMIT
REQUEST       REQUIRE       RESOURCE      ROLE
SECOND        STATUS        STRING        TEST
TRUE          VERSION       WITH
```

HTTP methods are also keywords:
```
GET POST PUT PATCH DELETE HEAD OPTIONS
```

### 2.3 Identifiers

**Syntax:**
```
identifier = letter { letter | digit | "_" }
letter = "a".."z" | "A".."Z"
digit = "0".."9"
```

**Rules:**
- Must start with a letter
- Case-sensitive
- Cannot be keywords
- No length limit (implementation-dependent)

**Valid Examples:**
```
userId
user_id
User
_internal  // allowed but discouraged
API_KEY
```

**Invalid Examples:**
```
123user    // starts with digit
user-id    // hyphen not allowed
true       // keyword
```

### 2.4 Literals

#### 2.4.1 String Literals

**Syntax:**
```
string-literal = '"' { string-character } '"'
string-character = any-character-except-quote-or-newline | escape-sequence
escape-sequence = "\" ( '"' | "\" | "n" | "r" | "t" )
```

**Examples:**
```
"Hello, World"
"User's data"
"Line 1\nLine 2"
"Path: \"C:\\Users\""
""  // empty string
```

**Invalid:**
```
"Unterminated string
'single quotes'  // only double quotes allowed
```

#### 2.4.2 Number Literals

**Syntax:**
```
number-literal = [ "-" ] digit { digit } [ "." digit { digit } ]
```

**Examples:**
```
42
-17
3.14159
0.5
-0.001
```

**Invalid:**
```
.5      // must have leading digit
42.     // must have trailing digit
1,000   // no comma separators
```

#### 2.4.3 Boolean Literals

**Syntax:**
```
boolean-literal = "true" | "false"
```

Case-sensitive. `TRUE`, `True`, `FALSE`, `False` are identifiers, not booleans.

#### 2.4.4 Null Literal

**Syntax:**
```
null-literal = "NULL"
```

Represents absence of value. Used in conditions to test for missing attributes.

### 2.5 Route Patterns

**Syntax:**
```
route-pattern = "/" path-segment { "/" path-segment }
path-segment = identifier | ":" identifier | "*"
```

**Components:**

- **Static segment:** `/users` - matches exactly
- **Parameter:** `/:id` - captures value into named parameter
- **Wildcard:** `/*` - matches any remaining path segments

**Examples:**
```
/users
/users/:id
/api/v1/documents/:docId
/admin/*
/files/:category/:filename
```

**Matching Rules:**

1. Static segments match literally (case-sensitive)
2. Parameters match any non-slash character sequence
3. Wildcards match zero or more path segments
4. Routes are matched in order of specificity (most specific first)

**Invalid:**
```
users           // must start with /
/users/:id/     // trailing slash ambiguous
/:id/:id        // duplicate parameter names
```

### 2.6 Comments

**Line Comments:**
```
// This is a line comment
ALLOW GET /users ROLE admin  // inline comment
```

**Block Comments:**
```
/*
 * Multi-line comment
 * for documentation
 */
```

Block comments do not nest.

### 2.7 Whitespace

Whitespace (spaces, tabs, newlines, carriage returns) is used to separate tokens but is otherwise ignored. Indentation has no syntactic meaning.

---

## 3. Type System

### 3.1 Primitive Types

| Type | Description | Example Values |
|------|-------------|----------------|
| `string` | UTF-8 text | `"Alice"`, `""` |
| `number` | IEEE 754 double | `42`, `-3.14` |
| `boolean` | Truth value | `true`, `false` |
| `date` | ISO 8601 timestamp | `"2026-10-11T09:50:00Z"` |
| `array` | Ordered list | `["admin", "user"]` |
| `object` | Key-value map | `{"id": 123}` |

### 3.2 Type Coercion

SafeAPI is **statically typed** with **no implicit coercion**.

Comparisons between incompatible types are **compile-time errors**:

```
// ERROR: Cannot compare string to number
IF request.role == 123
```

### 3.3 Null Handling

`NULL` represents missing or undefined values.

**Semantics:**
- Accessing a non-existent attribute returns `NULL`
- Any operation on `NULL` (except equality checks) returns `NULL`
- `NULL` is falsy in boolean contexts

**Examples:**
```
request.user.age == NULL     // true if age attribute missing
NULL == NULL                  // true
NULL != NULL                  // false
NULL < 10                     // NULL (neither true nor false)
```

**Indeterminate Conditions:**

If a condition evaluates to `NULL`, the rule **does not match** (fail-closed).

```
ALLOW GET /users ROLE admin IF request.age > 18
// If request.age is NULL, condition is NULL → rule doesn't match → deny
```

---

## 4. Policy Model

### 4.1 Policy Files

A SafeAPI policy file consists of declarations and rules evaluated as a single logical unit.

**Structure:**
```
VERSION "1.0"

IMPORT "common-roles.safe"

ROLE admin
RESOURCE Document { ... }
API /documents { ... }

ALLOW GET /documents ROLE user
DENY DELETE /documents ROLE guest
```

### 4.2 Import Semantics

`IMPORT` statements include external policy files.

**Rules:**
- Imports are resolved relative to the importing file
- Circular imports are forbidden (compile-time error)
- Imported declarations are merged into the current namespace
- Duplicate declarations cause errors

**Example:**
```
// roles.safe
ROLE admin
ROLE user

// main.safe
IMPORT "roles.safe"
ALLOW GET /users ROLE admin  // 'admin' from imported file
```

### 4.3 Default Policy

The **default policy** for any request is **DENY**.

This means:
- A request without matching ALLOW rules is denied
- An empty policy file denies all requests
- Missing role definitions deny access to those roles

### 4.4 Policy Combination

When multiple rules apply to a single request:

**Algorithm (Deny-Overrides):**
```
1. Collect all rules matching the request
2. If any DENY rule matches: DENY
3. If any ALLOW rule matches: ALLOW
4. Otherwise: DENY (default)
```

**Example:**
```
ALLOW GET /users ROLE admin
ALLOW GET /users ROLE moderator
DENY GET /users ROLE guest

// Request: GET /users, Role: admin → ALLOW
// Request: GET /users, Role: moderator → ALLOW
// Request: GET /users, Role: guest → DENY (explicit)
// Request: GET /users, Role: unknown → DENY (default)
```

### 4.5 Conflict Resolution

A **conflict** occurs when both ALLOW and DENY rules match the same request.

**Resolution:** DENY always wins (deny-overrides).

**Example:**
```
ALLOW DELETE /users/:id ROLE admin
DENY DELETE /users/:id ROLE admin IF request.user.id == "system"

// System admin trying to delete → DENY (explicit)
// Regular admin trying to delete → ALLOW
```

This is not ambiguous—it's intentional policy layering.

---

## 5. Language Constructs

### 5.1 Version Declaration

**Syntax:**
```
VERSION string-literal
```

**Purpose:** Specifies the SafeAPI language version for the policy file.

**Example:**
```
VERSION "1.0.0"
```

**Semantics:**
- Must appear before other statements (if present)
- Compiler validates compatibility
- Missing version defaults to latest

### 5.2 Role Declarations

**Syntax:**
```
ROLE identifier [ EXTENDS identifier { "," identifier } ] [ "{" role-properties "}" ]
```

**Purpose:** Defines named roles for use in access control rules.

**Examples:**

**Simple Role:**
```
ROLE guest
ROLE user
ROLE admin
```

**Role Inheritance:**
```
ROLE employee
ROLE manager EXTENDS employee
ROLE director EXTENDS manager
```

**Role with Properties:**
```
ROLE admin {
    DESCRIPTION "System administrator with full access"
    PERMISSIONS { read, write, delete, admin }
}
```

**Semantics:**
- Roles are unique identifiers
- Inheritance is transitive: `director` inherits from `manager` and `employee`
- Multiple inheritance is allowed
- Circular inheritance is forbidden (compile-time error)
- Roles without EXTENDS have no parent

**Inheritance Rules:**

If a rule applies to a role, it applies to all roles that extend it:

```
ROLE employee
ROLE manager EXTENDS employee

ALLOW GET /reports ROLE employee
// Managers also have access (inherit from employee)
```

### 5.3 Resource Declarations

**Syntax:**
```
RESOURCE identifier "{" { field-declaration } "}"

field-declaration = identifier ":" type [ "{" constraints "}" ]
```

**Purpose:** Defines structured data types with fields and constraints.

**Example:**
```
RESOURCE Document {
    id: string { required }
    title: string { required }
    content: string
    ownerId: string { required, owner: user }
    visibility: string { required }
    createdAt: date
}
```

**Field Constraints:**

| Constraint | Meaning |
|------------|---------|
| `required` | Field must be present |
| `owner: identifier` | Field identifies the resource owner |
| `visibility: level` | Field access level (public, private, protected) |

**Semantics:**
- Resources define data schemas
- Used for field-level access control
- Owner constraint enables ownership-based rules

### 5.4 Endpoint Declarations

**Syntax:**
```
API route-pattern [ "{" { endpoint-property } "}" ]
```

**Purpose:** Declares an API endpoint with properties.

**Examples:**

**Simple Endpoint:**
```
API /users
```

**With Authentication:**
```
API /admin/settings {
    REQUIRE AUTHENTICATION
}
```

**With Rate Limiting:**
```
API /search {
    RATE_LIMIT 100 PER MINUTE
}
```

**With Metadata:**
```
API /documents/:id {
    REQUIRE AUTHENTICATION
    RATE_LIMIT 1000 PER HOUR
    DESCRIPTION "Document retrieval endpoint"
}
```

**Semantics:**
- `REQUIRE AUTHENTICATION`: All requests must be authenticated
- `RATE_LIMIT n PER unit`: Maximum n requests per time unit
- Endpoint properties apply to all HTTP methods unless overridden

### 5.5 Access Rules

**Syntax:**
```
( ALLOW | DENY ) http-method route-pattern ( ROLE role-list | FIELD field-list ) [ IF condition ]
```

**Purpose:** Core authorization rules.

**Components:**

- **Action:** `ALLOW` or `DENY`
- **HTTP Method:** `GET`, `POST`, `PUT`, `PATCH`, `DELETE`, `HEAD`, `OPTIONS`, `*` (all methods)
- **Route Pattern:** Path with optional parameters
- **Target:** `ROLE` (role-based) or `FIELD` (field-based)
- **Condition:** Optional boolean expression

**Examples:**

**Basic Role Rule:**
```
ALLOW GET /users ROLE user, admin
DENY DELETE /users ROLE guest
```

**All Methods:**
```
ALLOW * /public ROLE guest
```

**Conditional Rule:**
```
ALLOW GET /users/:id ROLE user IF request.user.id == params.id
```

**Field-Level Rule:**
```
ALLOW FIELD email, phone ON /users/:id FOR ROLE admin
DENY FIELD ssn ON /users/:id FOR ROLE user
```

**Semantics:**

1. **Role-based rules:** Grant/deny access based on user role
2. **Field-based rules:** Control which fields are visible/editable
3. **Conditions:** Additional boolean constraints
4. **Method `*`:** Applies to all HTTP methods
5. **Role lists:** Multiple roles combined with OR (any role matches)

### 5.6 Conditions

**Syntax:**
```
IF condition-expression

condition-expression = or-expression
or-expression = and-expression { OR and-expression }
and-expression = comparison-expression { AND comparison-expression }
comparison-expression = primary-expression [ operator primary-expression ]
primary-expression = literal | attribute-access | function-call | "(" condition-expression ")" | NOT primary-expression
```

**Operators:**

| Operator | Meaning | Precedence |
|----------|---------|------------|
| `OR` | Logical OR | 5 (lowest) |
| `AND` | Logical AND | 4 |
| `==` | Equal | 3 |
| `!=` | Not equal | 3 |
| `<` | Less than | 3 |
| `>` | Greater than | 3 |
| `<=` | Less or equal | 3 |
| `>=` | Greater or equal | 3 |
| `NOT` | Logical negation | 2 |
| `()` | Grouping | 1 (highest) |

**Attribute Access:**

Access request context:
```
request.user.id
request.user.role
request.method
request.path
params.id          // route parameter
headers.authorization
body.title
```

**Examples:**

```
// Simple comparison
IF request.user.id == params.id

// Compound condition
IF request.user.role == "admin" AND request.method == "DELETE"

// Negation
IF NOT request.user.suspended

// Grouping
IF (request.user.age >= 18 AND request.user.verified) OR request.user.role == "admin"

// Null check
IF request.user.email != NULL
```

**Built-in Functions:**

```
hasRole(role-name)          // Check if user has role
isOwner(resource)           // Check if user owns resource
contains(array, value)      // Check array membership
startsWith(string, prefix)  // String prefix check
matches(string, pattern)    // Regular expression match
```

**Example:**
```
ALLOW DELETE /documents/:id ROLE user IF isOwner(params.id)
```

### 5.7 Ownership Rules

**Syntax:**
```
OWNER identifier CAN action-list ON identifier
```

**Purpose:** Define ownership-based permissions.

**Example:**
```
RESOURCE Document {
    id: string
    ownerId: string { owner: user }
}

OWNER user CAN read, write, delete ON Document
```

**Semantics:**
- Owner is determined by the `owner` constraint in resource definition
- Ownership check: `request.user.id == resource.ownerId`
- Automatically generates conditional rules

**Equivalent Expansion:**
```
OWNER user CAN read, write, delete ON Document

// Expands to:
ALLOW GET /documents/:id ROLE user IF request.user.id == document.ownerId
ALLOW PUT /documents/:id ROLE user IF request.user.id == document.ownerId
ALLOW DELETE /documents/:id ROLE user IF request.user.id == document.ownerId
```

### 5.8 Field-Level Permissions

**Syntax:**
```
( ALLOW | DENY ) FIELD field-list ON route-pattern FOR ROLE role-list
```

**Purpose:** Control access to individual resource fields.

**Example:**
```
RESOURCE User {
    id: string
    name: string
    email: string
    ssn: string
}

// Admins see all fields
ALLOW FIELD id, name, email, ssn ON /users/:id FOR ROLE admin

// Users see limited fields
ALLOW FIELD id, name, email ON /users/:id FOR ROLE user

// Guests see minimal fields
ALLOW FIELD id, name ON /users/:id FOR ROLE guest

// Explicit denial
DENY FIELD ssn ON /users/:id FOR ROLE user, guest
```

**Semantics:**
- Field permissions are evaluated after route-level permissions
- If no field rules match, all fields denied (default-deny)
- DENY field rules override ALLOW field rules
- Field lists use nested notation: `user.profile.email`

### 5.9 Invariants

**Syntax:**
```
INVARIANT identifier "{" condition-expression "}"
```

**Purpose:** Define cross-endpoint security constraints that must always hold.

**Example:**
```
INVARIANT no_guest_write {
    NOT (request.user.role == "guest" AND request.method != "GET")
}

INVARIANT require_auth_for_data {
    request.path.startsWith("/api/") AND request.authenticated == true
}
```

**Semantics:**
- Invariants are checked **before** rule evaluation
- If any invariant evaluates to `false`, request is denied
- Invariants apply globally to all endpoints
- Used for org-wide security policies

### 5.10 Test Declarations

**Syntax:**
```
TEST string-literal "{" { test-case } "}"

test-case = REQUEST http-method route-pattern [ AS identifier ] [ WITH test-data ] EXPECT expectation
```

**Purpose:** Embedded policy tests for validation.

**Example:**
```
TEST "Admin access control" {
    REQUEST GET /users AS admin EXPECT ALLOW
    REQUEST DELETE /users AS guest EXPECT DENY
    REQUEST POST /users/:id AS user WITH { "id": "self" } EXPECT ALLOW
}
```

**Semantics:**
- Tests are executed during compilation
- Failed tests cause compilation errors
- Tests document expected policy behavior
- `AS role` specifies the request role
- `WITH data` provides request context

---

## 6. Semantics

### 6.1 Request Evaluation

When a request arrives, the following evaluation occurs:

**Input:**
```
request = {
    method: "GET",
    path: "/users/123",
    user: { id: "456", role: "user" },
    params: { id: "123" },
    headers: { ... },
    body: { ... }
}
```

**Evaluation Steps:**

1. **Parse route:** Match request path against defined route patterns
2. **Extract parameters:** Bind route parameters (`:id` → `params.id`)
3. **Check invariants:** Evaluate all INVARIANT declarations
   - If any returns `false`: DENY
4. **Collect rules:** Find all rules matching method + route + role
5. **Evaluate conditions:** Test IF conditions for each rule
6. **Apply deny-overrides:**
   - If any DENY rule matched: DENY
   - If any ALLOW rule matched: ALLOW
   - Otherwise: DENY (default)
7. **Field filtering:** If ALLOW, apply field-level permissions

### 6.2 Route Matching

**Algorithm:**

Routes are matched in order of **specificity** (most specific first):

1. Exact path matches (no parameters or wildcards)
2. Parameterized paths (`:id`)
3. Wildcard paths (`*`)

**Example:**
```
API /users/admin        // highest priority
API /users/:id          // medium priority
API /users/*            // lowest priority
```

**Request `/users/admin`:**
- Matches `/users/admin` (exact match) ✓
- Also matches `/users/:id` (param match) but lower priority
- Also matches `/users/*` (wildcard) but lowest priority
- **Selected:** `/users/admin`

### 6.3 Role Resolution

**Inheritance Semantics:**

If `ROLE manager EXTENDS employee`, then a user with role `manager` has both `manager` and `employee` roles.

**Example:**
```
ROLE employee
ROLE manager EXTENDS employee
ROLE director EXTENDS manager

ALLOW GET /reports ROLE employee
ALLOW GET /salaries ROLE manager
ALLOW GET /strategy ROLE director

// User with role 'director' can access:
// - /reports (inherited from employee)
// - /salaries (inherited from manager)  
// - /strategy (direct permission)
```

**Multiple Inheritance:**
```
ROLE developer
ROLE qa_engineer
ROLE devops EXTENDS developer, qa_engineer

// devops inherits from both developer and qa_engineer
```

### 6.4 Condition Evaluation

**Short-Circuit Semantics:**

- `AND`: If left operand is `false`, right operand is not evaluated
- `OR`: If left operand is `true`, right operand is not evaluated

**Null Propagation:**

Any operation on `NULL` (except `==`, `!=`) returns `NULL`:

```
NULL < 10           → NULL
NULL AND true       → NULL
NULL OR true        → true   (short-circuit)
true OR NULL        → true   (short-circuit)
false AND NULL      → false  (short-circuit)
```

**Truthiness:**

- `true` → truthy
- `false`, `NULL`, `0`, `""` → falsy
- All other values → truthy

### 6.5 Field Visibility

**Algorithm:**

After route-level authorization succeeds, filter response fields:

1. Collect all field rules matching route + role
2. Apply deny-overrides:
   - Remove fields with DENY rules
   - Include fields with ALLOW rules (and no DENY)
3. If no field rules exist, return all fields (resource-level policy)

**Example:**
```
ALLOW FIELD name, email ON /users/:id FOR ROLE user
DENY FIELD email ON /users/:id FOR ROLE suspended_user

// Regular user requesting /users/123:
// Response: { "name": "Alice", "email": "alice@example.com" }

// Suspended user requesting /users/123:
// Response: { "name": "Alice" }  (email denied)
```

---

## 7. Error Handling

### 7.1 Compile-Time Errors

**Syntax Errors:**
- Invalid tokens
- Grammar violations
- Unterminated strings

**Semantic Errors:**
- Undefined roles or resources
- Type mismatches in conditions
- Circular role inheritance
- Circular imports
- Duplicate declarations
- Invalid route patterns
- Conflicting field constraints

**Example:**
```
ALLOW GET /users ROLE unknown_role
// ERROR: Role 'unknown_role' not declared
```

### 7.2 Runtime Behavior

SafeAPI policies do not "fail" at runtime—they evaluate to ALLOW or DENY.

**Indeterminate Conditions:**

If a condition cannot be evaluated (e.g., missing attribute, NULL propagation), the condition is treated as `false` (fail-closed):

```
ALLOW GET /users ROLE user IF request.age > 18
// If request.age is undefined: condition is NULL → false → rule doesn't match → DENY
```

**Missing Route:**

If no route matches the request path, the request is **DENIED** (default policy).

**Missing Role:**

If the user's role is not declared in the policy, the request is **DENIED**.

### 7.3 Error Messages

Compile-time errors include:
- Line and column number
- Error description
- Suggested fix (when applicable)

**Example:**
```
policy.safe:15:23: ERROR: Undefined role 'moderator'
  ALLOW GET /posts ROLE moderator
                        ^~~~~~~~~
  Did you mean 'moderator' (declared on line 8)?
```

---

## 8. Evaluation Model

### 8.1 Policy Compilation

**Phases:**

1. **Lexical Analysis:** Source → Tokens
2. **Syntax Analysis:** Tokens → AST
3. **Semantic Analysis:** AST → Validated AST
   - Resolve imports
   - Build symbol tables (roles, resources)
   - Type-check conditions
   - Detect conflicts
4. **IR Generation:** AST → Intermediate Representation
   - Expand ownership rules
   - Compute role hierarchies
   - Optimize rule sets
5. **Code Generation:** IR → Target code (JavaScript, JSON, etc.)

### 8.2 Policy Enforcement

**Runtime Data Structures:**

```javascript
// Compiled policy representation
{
  "routes": [
    {
      "pattern": "/users/:id",
      "rules": [
        {
          "method": "GET",
          "action": "ALLOW",
          "roles": ["user", "admin"],
          "condition": "request.user.id == params.id"
        }
      ]
    }
  ],
  "invariants": [...],
  "roles": {
    "admin": { "extends": ["user"] },
    "user": { "extends": [] }
  }
}
```

**Enforcement Algorithm:**

```
function enforce(request):
    # 1. Check invariants
    for invariant in policy.invariants:
        if not evaluate(invariant, request):
            return DENY
    
    # 2. Match route
    route = match_route(request.path)
    if not route:
        return DENY
    
    # 3. Expand user roles (including inheritance)
    user_roles = expand_roles(request.user.role)
    
    # 4. Collect matching rules
    allow_rules = []
    deny_rules = []
    
    for rule in route.rules:
        if rule.method == request.method or rule.method == "*":
            if any(role in user_roles for role in rule.roles):
                if evaluate_condition(rule.condition, request):
                    if rule.action == "ALLOW":
                        allow_rules.append(rule)
                    else:
                        deny_rules.append(rule)
    
    # 5. Apply deny-overrides
    if deny_rules:
        return DENY
    if allow_rules:
        return ALLOW
    return DENY  # default
```

### 8.3 Performance Considerations

**Optimization Strategies:**

1. **Rule Indexing:** Hash routes and methods for O(1) lookup
2. **Role Precomputation:** Flatten role hierarchies at compile-time
3. **Condition Compilation:** Compile conditions to native code
4. **Policy Caching:** Cache evaluation results for identical requests

**Complexity:**

- **Route matching:** O(log n) with trie-based matching
- **Rule evaluation:** O(m) where m is number of rules per route
- **Condition evaluation:** O(k) where k is condition complexity

Typical production policies with 100s of endpoints and 1000s of rules evaluate in **< 1ms per request**.

---

## 9. Future Extensions

### 9.1 Unsupported in v1.0

The following features are **not supported** in version 1.0 but may be added in future versions:

**1. Regular Expressions in Routes:**
```
API /files/:filename<[a-z0-9]+\.pdf>  // NOT SUPPORTED YET
```

**2. Array Operations:**
```
IF "admin" IN request.user.roles  // NOT SUPPORTED YET
```

**3. Time-Based Rules:**
```
ALLOW GET /reports ROLE user BETWEEN 09:00 AND 17:00  // NOT SUPPORTED YET
```

**4. IP-Based Rules:**
```
ALLOW * /admin ROLE admin FROM 192.168.1.0/24  // NOT SUPPORTED YET
```

**5. OAuth Scopes:**
```
REQUIRE SCOPE "read:users"  // NOT SUPPORTED YET
```

**6. Macro Definitions:**
```
MACRO is_admin { request.user.role == "admin" }  // NOT SUPPORTED YET
```

**7. Policy Versioning and Migration:**
```
POLICY v2 MIGRATES FROM v1 { ... }  // NOT SUPPORTED YET
```

### 9.2 Planned for v2.0

- JWT token validation and claims access
- Advanced rate limiting (sliding window, token bucket)
- Policy simulation and testing framework
- GraphQL query-level permissions
- ABAC (Attribute-Based Access Control) with complex attribute expressions

### 9.3 Extensibility

Implementations may provide **custom functions** via a plugin system:

```
// Hypothetical extension
IF validateToken(request.headers.authorization)
```

Custom functions must be documented and may not be portable across implementations.

---

## 10. Conformance

### 10.1 Language Version

Implementations must declare which SafeAPI language version they support.

Version string format: `MAJOR.MINOR.PATCH`

- **MAJOR:** Breaking syntax or semantic changes
- **MINOR:** Backward-compatible features
- **PATCH:** Bug fixes, clarifications

### 10.2 Implementation Requirements

A conforming SafeAPI implementation must:

1. Accept all syntactically valid programs per the EBNF grammar
2. Reject all syntactically invalid programs with appropriate errors
3. Implement the deny-overrides policy combination algorithm
4. Enforce default-deny semantics
5. Support all language constructs defined in this specification
6. Provide compile-time validation of policies
7. Generate enforceable output in at least one target format

### 10.3 Compliance Testing

The reference test suite validates:
- Lexer correctness (tokenization)
- Parser correctness (AST generation)
- Semantic analysis (error detection)
- Policy evaluation (ALLOW/DENY decisions)
- Edge cases (NULL handling, inheritance, conflicts)

---

## Appendix A: Reserved Words

All keywords are reserved and cannot be used as identifiers:

```
ALLOW AND API BOOLEAN CAN DATE DAY DELETE DENY DESCRIPTION
EXTENDS EXPECT FALSE FIELD FOR GET HEAD HOUR IF IMPORT
INVARIANT MINUTE NOT NULL NUMBER OBJECT ON OPERATIONS
OPTIONS OR OWNER PATCH PER PERMISSIONS POLICY POST PUT
RATE_LIMIT REQUEST REQUIRE RESOURCE ROLE SECOND STATUS
STRING TEST TRUE VERSION WITH
```

## Appendix B: Operator Precedence Table

| Precedence | Operator | Associativity | Example |
|------------|----------|---------------|---------|
| 1 (highest) | `()`, `.`, `f()` | Left | `(a OR b)`, `user.id`, `hasRole("admin")` |
| 2 | `NOT` | Right | `NOT condition` |
| 3 | `==`, `!=`, `<`, `>`, `<=`, `>=` | Left | `a == b`, `x < 10` |
| 4 | `AND` | Left | `a AND b` |
| 5 (lowest) | `OR` | Left | `a OR b` |

## Appendix C: Grammar Summary

See `grammar.ebnf` for the complete formal grammar.

---

**End of SafeAPI Language Specification v1.0.0**
