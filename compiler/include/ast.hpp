#pragma once
// safeapi/ast.hpp – Strongly-typed AST for the SafeAPI language.
// C++20 | SafeAPI compiler front-end – Milestone 3
//
// Every node carries a SourceSpan so precise diagnostics can point to the
// exact token range that produced the node.
//
// Visitor pattern
// ===============
// Two complementary traversal interfaces are provided:
//
//   ASTVisitor   – pure-virtual, non-mutating
//   ASTMutator   – pure-virtual, mutating (for transforms)
//
// Implement either interface and call node->accept(visitor).

#include "source_file.hpp"
#include "token.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace safeapi {

// ===========================================================================
// Forward declarations (needed for visitor interface before definitions)
// ===========================================================================
struct PolicyDecl;
struct ImportDecl;
struct VersionDecl;
struct RoleDecl;
struct ResourceDecl;
struct EndpointDecl;
struct RuleStmt;
struct FieldPermissionStmt;
struct OwnershipRule;
struct InvariantDecl;
struct TestDecl;

// Expressions
struct LiteralExpr;
struct AttributeExpr;
struct FunctionCallExpr;
struct UnaryExpr;
struct BinaryExpr;
struct GroupExpr;

// ===========================================================================
// Visitor interfaces
// ===========================================================================

/// Non-mutating visitor over statement-level AST nodes.
struct ASTVisitor {
    virtual ~ASTVisitor() = default;
    virtual void visit(const PolicyDecl&)         = 0;
    virtual void visit(const ImportDecl&)          = 0;
    virtual void visit(const VersionDecl&)         = 0;
    virtual void visit(const RoleDecl&)            = 0;
    virtual void visit(const ResourceDecl&)        = 0;
    virtual void visit(const EndpointDecl&)        = 0;
    virtual void visit(const RuleStmt&)            = 0;
    virtual void visit(const FieldPermissionStmt&) = 0;
    virtual void visit(const OwnershipRule&)       = 0;
    virtual void visit(const InvariantDecl&)       = 0;
    virtual void visit(const TestDecl&)            = 0;
};

/// Non-mutating visitor over expression-level AST nodes.
struct ExprVisitor {
    virtual ~ExprVisitor() = default;
    virtual void visit(const LiteralExpr&)      = 0;
    virtual void visit(const AttributeExpr&)    = 0;
    virtual void visit(const FunctionCallExpr&) = 0;
    virtual void visit(const UnaryExpr&)        = 0;
    virtual void visit(const BinaryExpr&)       = 0;
    virtual void visit(const GroupExpr&)        = 0;
};

// ===========================================================================
// Base node
// ===========================================================================

struct ASTNode {
    SourceSpan span;
    explicit ASTNode(SourceSpan s) : span(s) {}
    virtual ~ASTNode() = default;
    virtual void accept(ASTVisitor& v) const = 0;
};

// ===========================================================================
// Expressions
// ===========================================================================

struct Expr {
    SourceSpan span;
    explicit Expr(SourceSpan s) : span(s) {}
    virtual ~Expr() = default;
    virtual void accept(ExprVisitor& v) const = 0;
};

using ExprPtr = std::unique_ptr<Expr>;

/// A scalar literal: string, number, boolean, or NULL.
struct LiteralExpr : Expr {
    enum class Kind { String, Number, Boolean, Null };
    Kind        kind;
    std::string value;  ///< Raw text (for Number), interpreted text (String),
                        ///  "true"/"false" (Boolean), "" (Null).

    LiteralExpr(Kind k, std::string v, SourceSpan span)
        : Expr(span), kind(k), value(std::move(v)) {}

    void accept(ExprVisitor& v) const override { v.visit(*this); }
};

/// A chain of identifiers separated by dots: `request.user.id`.
struct AttributeExpr : Expr {
    std::vector<std::string> parts;   ///< ["request", "user", "id"]
    std::vector<SourceSpan>  part_spans;

    AttributeExpr(std::vector<std::string> p,
                  std::vector<SourceSpan> ps,
                  SourceSpan span)
        : Expr(span), parts(std::move(p)), part_spans(std::move(ps)) {}

    void accept(ExprVisitor& v) const override { v.visit(*this); }

    std::string dotted() const {
        std::string r;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (i) r += '.';
            r += parts[i];
        }
        return r;
    }
};

/// A function call: `hasRole("admin")`.
struct FunctionCallExpr : Expr {
    std::string            name;
    SourceSpan             name_span;
    std::vector<ExprPtr>   args;

    FunctionCallExpr(std::string n, SourceSpan ns,
                     std::vector<ExprPtr> a, SourceSpan span)
        : Expr(span), name(std::move(n)), name_span(ns), args(std::move(a)) {}

    void accept(ExprVisitor& v) const override { v.visit(*this); }
};

/// NOT <expr>
struct UnaryExpr : Expr {
    ExprPtr operand;

    UnaryExpr(ExprPtr op, SourceSpan span)
        : Expr(span), operand(std::move(op)) {}

    void accept(ExprVisitor& v) const override { v.visit(*this); }
};

/// <lhs> <op> <rhs>  where op ∈ {AND, OR, ==, !=, <, <=, >, >=}
struct BinaryExpr : Expr {
    TokenKind op;
    ExprPtr   lhs;
    ExprPtr   rhs;
    SourceSpan op_span;

    BinaryExpr(TokenKind op, ExprPtr lhs, ExprPtr rhs,
               SourceSpan op_span, SourceSpan span)
        : Expr(span), op(op), lhs(std::move(lhs)), rhs(std::move(rhs)),
          op_span(op_span) {}

    void accept(ExprVisitor& v) const override { v.visit(*this); }
};

/// ( <expr> )
struct GroupExpr : Expr {
    ExprPtr inner;

    GroupExpr(ExprPtr e, SourceSpan span)
        : Expr(span), inner(std::move(e)) {}

    void accept(ExprVisitor& v) const override { v.visit(*this); }
};

// ===========================================================================
// Route pattern
// ===========================================================================

/// A single segment of a route pattern.
struct PathSegment {
    enum class Kind {
        Static,    ///< /users
        Param,     ///< :id
        Wildcard,  ///< *
    };
    Kind        kind;
    std::string name;   ///< identifier text (empty for Wildcard)
    SourceSpan  span;
};

/// A parsed route pattern like /users/:id/*.
struct RoutePattern {
    std::vector<PathSegment> segments;
    SourceSpan               span;

    std::string to_string() const {
        std::string result;
        for (const auto& seg : segments) {
            result += '/';
            switch (seg.kind) {
                case PathSegment::Kind::Static:   result += seg.name; break;
                case PathSegment::Kind::Param:    result += ':'; result += seg.name; break;
                case PathSegment::Kind::Wildcard: result += '*'; break;
            }
        }
        return result.empty() ? "/" : result;
    }

    std::string render() const { return to_string(); }
};

// ===========================================================================
// HTTP method and rule action
// ===========================================================================

enum class HttpMethod {
    GET, POST, PUT, PATCH, DELETE, HEAD, OPTIONS,
    ALL   ///< The '*' wildcard method.
};

std::string_view http_method_name(HttpMethod m);
HttpMethod       token_to_http_method(TokenKind k);   ///< asserts is_http_method

enum class RuleAction { ALLOW, DENY };

// ===========================================================================
// Field access  (used in FIELD rules)
// ===========================================================================

struct FieldAccess {
    std::string resource;   ///< may be empty
    std::string field;
    SourceSpan  span;
};

// ===========================================================================
// Statement-level nodes
// ===========================================================================

/// `VERSION "1.0.0"`
struct VersionDecl : ASTNode {
    std::string version;
    VersionDecl(std::string v, SourceSpan span)
        : ASTNode(span), version(std::move(v)) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `IMPORT "path/to/file.safe"`
struct ImportDecl : ASTNode {
    std::string path;
    ImportDecl(std::string p, SourceSpan span)
        : ASTNode(span), path(std::move(p)) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `POLICY identifier [ { metadata } ]`
struct PolicyDecl : ASTNode {
    std::string name;
    SourceSpan  name_span;

    struct Entry {
        std::string key;
        ExprPtr     value;
        SourceSpan  span;
    };
    std::vector<Entry> metadata;

    PolicyDecl(std::string n, SourceSpan ns, SourceSpan span)
        : ASTNode(span), name(std::move(n)), name_span(ns) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `ROLE identifier [ EXTENDS id, … ] [ { props } ]`
struct RoleDecl : ASTNode {
    std::string              name;
    SourceSpan               name_span;
    std::vector<std::string> extends_list;
    std::vector<SourceSpan>  extends_spans;

    struct Property {
        enum class Kind { Description, Permissions };
        Kind                     kind;
        std::string              description;     ///< for Kind::Description
        std::vector<std::string> permissions;     ///< for Kind::Permissions
        std::vector<SourceSpan>  permission_spans;
        SourceSpan               span;
    };
    std::vector<Property> properties;

    RoleDecl(std::string n, SourceSpan ns, SourceSpan span)
        : ASTNode(span), name(std::move(n)), name_span(ns) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// Field declaration inside a RESOURCE block.
struct ResourceField {
    std::string name;
    SourceSpan  name_span;
    std::string type;       ///< "string" | "number" | "boolean" | "date" | "array" | "object"
    SourceSpan  type_span;

    struct Constraint {
        enum class Kind { Required, Owner, Visibility };
        Kind       kind;
        std::string value;  ///< owner name or visibility level
        SourceSpan  span;
    };
    std::vector<Constraint> constraints;
    SourceSpan              span;
};

/// `RESOURCE identifier { fields… }`
struct ResourceDecl : ASTNode {
    std::string               name;
    SourceSpan                name_span;
    std::vector<ResourceField> fields;

    ResourceDecl(std::string n, SourceSpan ns, SourceSpan span)
        : ASTNode(span), name(std::move(n)), name_span(ns) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `API route-pattern [ { properties } ]`
struct EndpointDecl : ASTNode {
    RoutePattern route;
    bool         require_auth = false;

    struct RateLimit {
        double     rate;     ///< the number literal
        std::string unit;    ///< SECOND | MINUTE | HOUR | DAY
        SourceSpan span;
    };
    std::optional<RateLimit> rate_limit;
    std::optional<std::string> description;

    EndpointDecl(RoutePattern r, SourceSpan span)
        : ASTNode(span), route(std::move(r)) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `(ALLOW|DENY) method route (ROLE id,…) [IF expr]`
struct RuleStmt : ASTNode {
    RuleAction               action;
    HttpMethod               method;
    SourceSpan               method_span;
    RoutePattern             route;
    std::vector<std::string> roles;
    std::vector<SourceSpan>  role_spans;
    ExprPtr                  condition;  ///< nullptr if no IF clause

    RuleStmt(RuleAction a, HttpMethod m, SourceSpan ms,
             RoutePattern r, SourceSpan span)
        : ASTNode(span), action(a), method(m), method_span(ms), route(std::move(r)) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `(ALLOW|DENY) FIELD field,… ON route FOR ROLE id,…`
struct FieldPermissionStmt : ASTNode {
    RuleAction                action;
    std::vector<FieldAccess>  fields;
    RoutePattern              route;
    std::vector<std::string>  roles;
    std::vector<SourceSpan>   role_spans;

    FieldPermissionStmt(RuleAction a, SourceSpan span)
        : ASTNode(span), action(a) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `OWNER id CAN action,… ON id`
struct OwnershipRule : ASTNode {
    std::string              owner_role;
    std::vector<std::string> actions;
    std::string              resource;
    SourceSpan               resource_span;

    OwnershipRule(std::string owner, SourceSpan span)
        : ASTNode(span), owner_role(std::move(owner)) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// `INVARIANT identifier { expr }`
struct InvariantDecl : ASTNode {
    std::string name;
    SourceSpan  name_span;
    ExprPtr     condition;

    InvariantDecl(std::string n, SourceSpan ns, SourceSpan span)
        : ASTNode(span), name(std::move(n)), name_span(ns) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

/// A single test case inside a TEST block.
struct TestCase {
    HttpMethod               method;
    RoutePattern             route;
    std::optional<std::string> as_role;   ///< AS identifier
    std::optional<SourceSpan>  as_span;

    struct WithData {
        std::string key;
        ExprPtr     value;
    };
    std::vector<WithData> with_data;

    /// Expectation: ALLOW, DENY, or STATUS <number>
    enum class ExpectKind { Allow, Deny, Status };
    ExpectKind   expect_kind;
    std::string  expect_status;  ///< for Status kind

    SourceSpan span;
};

/// `TEST "name" { cases… }`
struct TestDecl : ASTNode {
    std::string            description;
    std::vector<TestCase>  cases;

    TestDecl(std::string desc, SourceSpan span)
        : ASTNode(span), description(std::move(desc)) {}
    void accept(ASTVisitor& v) const override { v.visit(*this); }
};

// ===========================================================================
// Program (top-level)
// ===========================================================================

/// A fully-parsed SafeAPI source file.
struct Program {
    std::vector<std::unique_ptr<ASTNode>> statements;
    SourceSpan span;  ///< whole-file span

    void accept_all(ASTVisitor& v) const {
        for (const auto& s : statements) s->accept(v);
    }
};

} // namespace safeapi
