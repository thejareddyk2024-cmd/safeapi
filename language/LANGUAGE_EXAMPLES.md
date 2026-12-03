# SafeAPI Language Examples

**Version:** 1.0.0  
**Date:** 2026-10-11

This document provides comprehensive examples of SafeAPI language constructs, organized by feature. Each example includes explanation and expected behavior.

---

## Table of Contents

1. [Valid Examples](#valid-examples)
2. [Invalid Examples](#invalid-examples)
3. [Policy Combinations](#policy-combinations)
4. [Complex Scenarios](#complex-scenarios)

---

## 1. Valid Examples

### 1.1 Basic Access Control

**Example: Simple Role-Based Access**
```
VERSION "1.0.0"

// Define roles
ROLE guest
ROLE user
ROLE admin

// Public read access
ALLOW GET /health ROLE guest, user, admin

// Authenticated user access
ALLOW GET /profile ROLE user, admin
ALLOW POST /profile ROLE user, admin

// Admin-only access
ALLOW DELETE /users/:id ROLE admin
```

**Explanation:**
- `guest` can only read health endpoint
- `user` and `admin` can read/write profile
- Only `admin` can delete users

---

### 1.2 Role Inheritance

**Example: Hierarchical Roles**
```
VERSION "1.0.0"

// Define role hierarchy
ROLE user
ROLE moderator EXTENDS user
ROLE admin EXTENDS moderator

// Apply to endpoints
ALLOW GET /posts ROLE user
ALLOW DELETE /posts/:id ROLE moderator
ALLOW POST /announcements ROLE admin

// Result:
// - user: can GET /posts
// - moderator: can GET /posts, DELETE /posts/:id (inherits from user)
// - admin: can do all above + POST /announcements
```

**Explanation:**
- `moderator` automatically inherits permissions from `user`
- `admin` inherits from both `moderator` and `user` transitively

---

### 1.3 Route Parameters

**Example: Dynamic Routes**
```
VERSION "1.0.0"

ROLE user

// Allow users to access their own data
ALLOW GET /users/:id ROLE user IF request.user.id == params.id
ALLOW PUT /users/:id ROLE user IF request.user.id == params.id

// Allow access to nested resources
ALLOW GET /users/:userId/posts/:postId ROLE user
```

**Explanation:**
- `:id` captures the user ID from the URL
- Condition checks if authenticated user matches the requested ID
- Supports nested parameters: `userId` and `postId`

---

### 1.4 Conditional Access

**Example: Attribute-Based Conditions**
```
VERSION "1.0.0"

ROLE user
ROLE admin

// Age-restricted content
ALLOW GET /adult-content ROLE user IF request.user.age >= 18

// Owner-only edit
ALLOW PUT /posts/:id ROLE user IF request.user.id == body.authorId

// Compound conditions
ALLOW DELETE /posts/:id ROLE user IF request.user.id == body.authorId OR request.user.role == "admin"

// Null safety
ALLOW GET /premium ROLE user IF request.user.subscription != NULL
```

**Explanation:**
- Conditions use `request`, `params`, `body`, `headers` context
- Compound conditions support `AND`, `OR`, `NOT`
- Missing attributes evaluate to `NULL` (fail-closed)

---

### 1.5 Resource Definitions

**Example: Structured Resources**
```
VERSION "1.0.0"

RESOURCE Document {
    id: string { required }
    title: string { required }
    content: string
    ownerId: string { required, owner: user }
    visibility: string { required }
    createdAt: date
    tags: array
}

ROLE user
ROLE admin

// Resource-aware rules
API /documents/:id {
    REQUIRE AUTHENTICATION
}

ALLOW GET /documents/:id ROLE user
ALLOW POST /documents ROLE user
```

**Explanation:**
- Resources define data schemas
- Constraints: `required`, `owner`
- Used for field-level permissions (see below)

---

### 1.6 Field-Level Permissions

**Example: Field Access Control**
```
VERSION "1.0.0"

RESOURCE User {
    id: string
    name: string
    email: string
    phone: string
    ssn: string
    salary: number
}

ROLE guest
ROLE user
ROLE hr
ROLE admin

// Different roles see different fields
ALLOW FIELD id, name ON /users/:id FOR ROLE guest
ALLOW FIELD id, name, email ON /users/:id FOR ROLE user
ALLOW FIELD id, name, email, phone, salary ON /users/:id FOR ROLE hr
ALLOW FIELD id, name, email, phone, ssn, salary ON /users/:id FOR ROLE admin

// Explicit denial
DENY FIELD ssn ON /users/:id FOR ROLE user, hr
```

**Explanation:**
- Field visibility varies by role
- `DENY` rules override `ALLOW` rules
- After authorization, response is filtered to allowed fields

---

### 1.7 Ownership Rules

**Example: Owner-Based Access**
```
VERSION "1.0.0"

RESOURCE Document {
    id: string { required }
    ownerId: string { required, owner: user }
    content: string
}

ROLE user
ROLE admin

// Owner can manage their documents
OWNER user CAN read, write, delete ON Document

// Admins have full access
ALLOW * /documents/:id ROLE admin
```

**Explanation:**
- `OWNER` rule expands to conditional rules
- Automatically checks `request.user.id == document.ownerId`
- Equivalent to writing explicit conditional rules

---

### 1.8 Authentication Requirements

**Example: Endpoint Authentication**
```
VERSION "1.0.0"

ROLE guest
ROLE user

// Public endpoints
ALLOW GET /health ROLE guest
ALLOW GET /about ROLE guest

// Protected endpoints require authentication
API /api/users {
    REQUIRE AUTHENTICATION
}

ALLOW GET /api/users ROLE user
ALLOW POST /api/users ROLE user
```

**Explanation:**
- `REQUIRE AUTHENTICATION` enforces authentication for all methods
- Unauthenticated requests to `/api/users` are denied before role checks

---

### 1.9 Rate Limiting

**Example: Rate Limit Specifications**
```
VERSION "1.0.0"

ROLE user

// Different rate limits for different endpoints
API /search {
    RATE_LIMIT 100 PER MINUTE
}

API /upload {
    RATE_LIMIT 10 PER HOUR
}

API /analytics {
    RATE_LIMIT 1000 PER DAY
}

ALLOW GET /search ROLE user
ALLOW POST /upload ROLE user
ALLOW GET /analytics ROLE user
```

**Explanation:**
- Rate limits prevent abuse
- Time units: `SECOND`, `MINUTE`, `HOUR`, `DAY`
- Enforced before authorization

---

### 1.10 Deny-Overrides Semantics

**Example: Explicit Denials**
```
VERSION "1.0.0"

ROLE user
ROLE suspended_user EXTENDS user
ROLE admin

// General permissions
ALLOW GET /posts ROLE user
ALLOW POST /posts ROLE user

// Explicit denials for suspended users
DENY POST /posts ROLE suspended_user
DENY PUT /posts/:id ROLE suspended_user

// Admin always allowed
ALLOW * /posts ROLE admin
ALLOW * /posts/:id ROLE admin
```

**Explanation:**
- `suspended_user` inherits from `user` but has explicit denials
- `DENY` rules always win over `ALLOW` rules
- Even inherited permissions are overridden

---

### 1.11 Wildcard Methods

**Example: All HTTP Methods**
```
VERSION "1.0.0"

ROLE admin

// Admin has full access to all endpoints
ALLOW * /admin ROLE admin
ALLOW * /admin/* ROLE admin

// Equivalent to:
// ALLOW GET /admin ROLE admin
// ALLOW POST /admin ROLE admin
// ALLOW PUT /admin ROLE admin
// ALLOW DELETE /admin ROLE admin
// ... etc
```

**Explanation:**
- `*` matches all HTTP methods
- Simplifies admin-level permissions

---

### 1.12 Wildcard Routes

**Example: Path Wildcards**
```
VERSION "1.0.0"

ROLE admin
ROLE user

// Admin access to entire admin section
ALLOW * /admin/* ROLE admin

// Users cannot access admin routes
DENY * /admin/* ROLE user

// Specific exception
ALLOW GET /admin/help ROLE user
```

**Explanation:**
- `*` in route matches any remaining path segments
- More specific routes override wildcards
- `/admin/help` is more specific than `/admin/*`

---

### 1.13 Multiple Role Lists

**Example: OR Semantics**
```
VERSION "1.0.0"

ROLE developer
ROLE qa_engineer
ROLE product_manager

// Multiple roles in a single rule (OR logic)
ALLOW GET /releases ROLE developer, qa_engineer, product_manager
ALLOW POST /bugs ROLE developer, qa_engineer

// Any listed role grants access
```

**Explanation:**
- Role lists use OR semantics
- A user with any listed role is authorized

---

### 1.14 Invariants

**Example: Cross-Endpoint Constraints**
```
VERSION "1.0.0"

ROLE guest
ROLE user
ROLE admin

// Global security invariants
INVARIANT no_guest_writes {
    NOT (request.user.role == "guest" AND request.method != "GET")
}

INVARIANT api_requires_auth {
    NOT (request.path.startsWith("/api/") AND request.authenticated == false)
}

// Regular rules
ALLOW GET /posts ROLE guest
ALLOW POST /posts ROLE user
```

**Explanation:**
- Invariants checked before rules
- If any invariant fails, request is denied
- Used for organization-wide policies

---

### 1.15 Test Declarations

**Example: Policy Tests**
```
VERSION "1.0.0"

ROLE guest
ROLE user
ROLE admin

ALLOW GET /posts ROLE guest, user, admin
ALLOW POST /posts ROLE user, admin
DENY POST /posts ROLE guest

TEST "Post access control" {
    REQUEST GET /posts AS guest EXPECT ALLOW
    REQUEST GET /posts AS user EXPECT ALLOW
    REQUEST POST /posts AS user EXPECT ALLOW
    REQUEST POST /posts AS guest EXPECT DENY
    REQUEST DELETE /posts AS admin EXPECT DENY  // No DELETE rule defined
}
```

**Explanation:**
- Tests validate expected policy behavior
- Executed at compile-time
- Failed tests cause compilation errors

---

### 1.16 Policy Imports

**Example: Modular Policies**

**File: `common-roles.safe`**
```
VERSION "1.0.0"

ROLE guest
ROLE user
ROLE moderator EXTENDS user
ROLE admin EXTENDS moderator
```

**File: `main.safe`**
```
VERSION "1.0.0"

IMPORT "common-roles.safe"

// Use imported roles
ALLOW GET /posts ROLE user
ALLOW DELETE /posts/:id ROLE moderator
ALLOW * /admin/* ROLE admin
```

**Explanation:**
- Imports are relative to importing file
- Imported declarations merge into namespace
- Enables policy reuse

---

### 1.17 Complex Conditions

**Example: Nested Boolean Logic**
```
VERSION "1.0.0"

ROLE user

ALLOW GET /documents/:id ROLE user IF 
    (request.user.id == document.ownerId OR request.user.role == "admin")
    AND request.user.suspended == false
    AND (document.visibility == "public" OR document.sharedWith.contains(request.user.id))

ALLOW DELETE /documents/:id ROLE user IF
    request.user.id == document.ownerId
    AND NOT document.locked
    AND (request.user.permissions.contains("delete") OR request.user.role == "admin")
```

**Explanation:**
- Supports deep nesting with parentheses
- Operator precedence: `NOT` > comparison > `AND` > `OR`
- Short-circuit evaluation

---

### 1.18 Null Handling

**Example: Missing Attributes**
```
VERSION "1.0.0"

ROLE user

// Safe null checks
ALLOW GET /premium ROLE user IF request.user.subscription != NULL

// Null propagation (fail-closed)
ALLOW GET /age-restricted ROLE user IF request.user.age >= 18
// If age is NULL: NULL >= 18 → NULL → condition false → DENY

// Explicit null comparison
ALLOW GET /optional ROLE user IF request.query.filter == NULL OR request.query.filter == "active"
```

**Explanation:**
- Missing attributes return `NULL`
- Operations on `NULL` return `NULL` (except `==`, `!=`)
- `NULL` is falsy (conditions fail closed)

---

## 2. Invalid Examples

These examples demonstrate **compile-time errors**.

### 2.1 Syntax Errors

**Example: Invalid Token**
```
ALLOW GET /users ROLE admin & moderator
                             ^
ERROR: Unexpected token '&'. Did you mean ','?
```

**Example: Missing Keyword**
```
GET /users ROLE admin
^
ERROR: Expected ALLOW or DENY before HTTP method
```

**Example: Unterminated String**
```
VERSION "1.0.0
            ^
ERROR: Unterminated string literal
```

---

### 2.2 Semantic Errors

**Example: Undefined Role**
```
ALLOW GET /posts ROLE unknown_role
                      ^~~~~~~~~~~
ERROR: Role 'unknown_role' not declared
```

**Example: Undefined Resource**
```
OWNER user CAN read ON NonExistentResource
                       ^~~~~~~~~~~~~~~~~~~
ERROR: Resource 'NonExistentResource' not declared
```

**Example: Type Mismatch**
```
ALLOW GET /users ROLE admin IF request.user.age == "18"
                                               ^~~~~~~
ERROR: Cannot compare number with string (age is number, "18" is string)
```

---

### 2.3 Circular Dependencies

**Example: Circular Role Inheritance**
```
ROLE a EXTENDS b
ROLE b EXTENDS c
ROLE c EXTENDS a
            ^
ERROR: Circular inheritance detected: a -> b -> c -> a
```

**Example: Circular Imports**
```
// a.safe
IMPORT "b.safe"

// b.safe
IMPORT "a.safe"
       ^
ERROR: Circular import detected: a.safe -> b.safe -> a.safe
```

---

### 2.4 Invalid Route Patterns

**Example: Missing Leading Slash**
```
API users
    ^
ERROR: Route pattern must start with '/'
```

**Example: Duplicate Parameters**
```
API /posts/:id/comments/:id
                         ^
ERROR: Duplicate parameter name 'id' in route
```

**Example: Trailing Slash Ambiguity**
```
API /users/:id/
              ^
ERROR: Trailing slash in route pattern (ambiguous)
```

---

### 2.5 Invalid Field Constraints

**Example: Conflicting Constraints**
```
RESOURCE Document {
    ownerId: string { owner: user, owner: admin }
                                  ^
ERROR: Duplicate 'owner' constraint
}
```

**Example: Unknown Constraint**
```
RESOURCE User {
    email: string { unique: true }
                    ^
ERROR: Unknown constraint 'unique' (supported: required, owner, visibility)
}
```

---

### 2.6 Invalid Conditions

**Example: Invalid Function**
```
ALLOW GET /users ROLE admin IF unknownFunction(request.user.id)
                               ^
ERROR: Unknown function 'unknownFunction'
```

**Example: Invalid Attribute Access**
```
ALLOW GET /users ROLE admin IF request.user..id
                                           ^^
ERROR: Empty identifier in attribute access
```

---

### 2.7 Duplicate Declarations

**Example: Duplicate Role**
```
ROLE admin
ROLE admin
     ^
ERROR: Role 'admin' already declared (line 1)
```

**Example: Duplicate Endpoint**
```
API /users
API /users
    ^
ERROR: Endpoint '/users' already declared (line 1)
```

---

## 3. Policy Combinations

### 3.1 Deny-Overrides in Action

**Example: Conflicting Rules**
```
VERSION "1.0.0"

ROLE user
ROLE banned_user EXTENDS user

// General permission
ALLOW GET /posts ROLE user

// Explicit denial
DENY GET /posts ROLE banned_user

// Test behavior
TEST "Deny-overrides" {
    REQUEST GET /posts AS user EXPECT ALLOW
    REQUEST GET /posts AS banned_user EXPECT DENY
}
```

**Evaluation:**
- User with role `banned_user`: inherits ALLOW from `user`, but DENY overrides → **DENY**
- User with role `user`: only ALLOW matches → **ALLOW**

---

### 3.2 Multiple Matching Rules

**Example: OR Combination**
```
VERSION "1.0.0"

ROLE developer
ROLE qa

ALLOW GET /releases ROLE developer
ALLOW GET /releases ROLE qa

// Both rules match for user with multiple roles
// Result: ALLOW (either rule is sufficient)
```

**Evaluation:**
- If user has `developer` role: first rule matches → **ALLOW**
- If user has `qa` role: second rule matches → **ALLOW**
- If user has both: both rules match → **ALLOW**

---

### 3.3 Conditional Precedence

**Example: Conditional vs. Unconditional**
```
VERSION "1.0.0"

ROLE user

ALLOW GET /documents/:id ROLE user IF request.user.id == document.ownerId
ALLOW GET /documents/:id ROLE user IF document.visibility == "public"

// If either condition is true: ALLOW
// Conditions are evaluated independently and combined with OR
```

**Evaluation:**
- Document is public: second rule matches → **ALLOW**
- Document is private but user is owner: first rule matches → **ALLOW**
- Document is private and user is not owner: no rules match → **DENY**

---

### 3.4 Field-Level Combination

**Example: Field Filtering**
```
VERSION "1.0.0"

RESOURCE User {
    id: string
    name: string
    email: string
    phone: string
}

ROLE user
ROLE admin

// User sees limited fields
ALLOW FIELD id, name, email ON /users/:id FOR ROLE user

// Admin sees all fields
ALLOW FIELD id, name, email, phone ON /users/:id FOR ROLE admin

// Explicit denial for sensitive field
DENY FIELD phone ON /users/:id FOR ROLE user
```

**Evaluation:**
- `user` role: ALLOW id, name, email; DENY phone → **Sees: id, name, email**
- `admin` role: ALLOW all fields; no DENY → **Sees: id, name, email, phone**

---

## 4. Complex Scenarios

### 4.1 Multi-Tenant Access

**Example: Tenant Isolation**
```
VERSION "1.0.0"

RESOURCE Document {
    id: string
    tenantId: string { required }
    ownerId: string
}

ROLE user

INVARIANT tenant_isolation {
    request.user.tenantId == document.tenantId
}

ALLOW GET /documents/:id ROLE user
ALLOW POST /documents ROLE user
```

**Explanation:**
- Invariant ensures users only access documents in their tenant
- Applied globally across all endpoints
- Prevents cross-tenant data leakage

---

### 4.2 Time-Limited Access (Future Feature)

**Note:** Time-based rules are **not supported in v1.0** but shown for illustration.

```
// NOT SUPPORTED IN V1.0
ALLOW GET /reports ROLE user BETWEEN 09:00 AND 17:00 ON WEEKDAYS
```

**Alternative in v1.0:** Use conditions with external time service

```
ALLOW GET /reports ROLE user IF request.timestamp >= "2026-10-11T09:00:00Z" AND request.timestamp <= "2026-10-11T17:00:00Z"
```

---

### 4.3 Cascading Permissions

**Example: Nested Resource Hierarchy**
```
VERSION "1.0.0"

ROLE user

// Allow access to user's resources
ALLOW GET /users/:userId ROLE user IF request.user.id == params.userId
ALLOW GET /users/:userId/posts ROLE user IF request.user.id == params.userId
ALLOW GET /users/:userId/posts/:postId ROLE user IF request.user.id == params.userId

// Alternative: wildcard
ALLOW GET /users/:userId/* ROLE user IF request.user.id == params.userId
```

**Explanation:**
- Permissions cascade down nested routes
- Wildcard simplifies permission management

---

### 4.4 Default-Deny Demonstration

**Example: Missing Rules**
```
VERSION "1.0.0"

ROLE user

ALLOW GET /posts ROLE user
// No POST rule defined

TEST "Default deny" {
    REQUEST GET /posts AS user EXPECT ALLOW
    REQUEST POST /posts AS user EXPECT DENY     // No matching rule
    REQUEST DELETE /posts AS user EXPECT DENY   // No matching rule
    REQUEST GET /admin AS user EXPECT DENY      // No route defined
}
```

**Explanation:**
- Only explicitly allowed actions are permitted
- Missing rules default to DENY
- Missing routes default to DENY

---

### 4.5 Role Explosion (Anti-Pattern)

**Example: What NOT to Do**
```
// ANTI-PATTERN: Too many fine-grained roles
ROLE read_users
ROLE write_users
ROLE delete_users
ROLE read_posts
ROLE write_posts
ROLE delete_posts
// ... hundreds of roles

// Better: Use conditions
ROLE user
ROLE admin

ALLOW GET /users ROLE user
ALLOW POST /users ROLE admin
ALLOW DELETE /users ROLE admin
```

**Explanation:**
- Avoid role explosion
- Use conditions for fine-grained control
- Keep role hierarchy manageable

---

### 4.6 Public + Authenticated Endpoints

**Example: Mixed Access Levels**
```
VERSION "1.0.0"

ROLE guest
ROLE user

// Public endpoints (no authentication)
ALLOW GET /health ROLE guest
ALLOW GET /posts ROLE guest

// Authenticated endpoints
API /api {
    REQUIRE AUTHENTICATION
}

ALLOW GET /api/profile ROLE user
ALLOW POST /api/posts ROLE user
```

**Explanation:**
- Public endpoints accessible without authentication
- `/api` subtree requires authentication
- Role checks applied after authentication

---

## 5. Summary

### Key Takeaways

✅ **Valid Patterns:**
- Role-based access with inheritance
- Conditional rules with boolean logic
- Field-level permissions
- Deny-overrides semantics
- Default-deny behavior

❌ **Invalid Patterns:**
- Undefined roles or resources
- Circular dependencies
- Type mismatches
- Invalid syntax

🔒 **Security Model:**
- Explicit is better than implicit
- Deny overrides allow
- Missing rules deny by default
- Conditions fail closed on NULL

---

**Next Steps:**
1. Review the [Language Specification](LANGUAGE_SPEC.md) for formal semantics
2. Study the [Grammar](grammar.ebnf) for syntax details
3. Explore example policies in the `examples/` directory
