#pragma once
// safeapi/typed_ir.hpp – Typed, target-independent IR for validated policies.
// C++20 | SafeAPI compiler – Milestone 5

#include "ast.hpp"
#include "diagnostic.hpp"
#include "semantic.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace safeapi {

// ===========================================================================
// IR type system
// ===========================================================================

enum class IRType {
    String,
    Number,
    Boolean,
    Date,
    Array,
    Object,
    Unknown,  ///< type not statically determinable
};

std::string_view ir_type_name(IRType t);
IRType           ir_type_from_string(const std::string& s);  ///< "string"→String etc.

// ===========================================================================
// IR value (constant folding / literal representation)
// ===========================================================================

struct IRValue {
    IRType      type  = IRType::Unknown;
    std::string raw;  ///< raw text representation

    static IRValue from_literal(const LiteralExpr& lit);
    std::string to_json() const;
};

// ===========================================================================
// IR condition expression (serialisable, verifiable)
// ===========================================================================

struct IRCondition {
    enum class Kind {
        Literal,        ///< true / false / number / string constant
        Attribute,      ///< dotted path: request.user.id
        FunctionCall,   ///< hasRole("admin")
        UnaryNot,       ///< NOT <sub>
        BinaryAnd,      ///< <l> AND <r>
        BinaryOr,       ///< <l> OR  <r>
        Comparison,     ///< <l> == / != / < / <= / > / >= <r>
    };

    Kind        kind = Kind::Literal;
    std::string op;          ///< operator name for Comparison / FunctionCall
    IRValue     value;       ///< for Literal / Attribute
    std::string attribute;   ///< dotted path for Attribute / FunctionCall name
    std::vector<std::shared_ptr<IRCondition>> children; ///< sub-expressions
    SourceSpan  span;

    std::string to_json(int indent = 0) const;

    static std::shared_ptr<IRCondition> lower(const Expr* expr);
};

// ===========================================================================
// IR field reference
// ===========================================================================

struct IRFieldRef {
    std::string resource;   ///< may be empty (inferred from route)
    std::string field;
    IRType      type = IRType::Unknown;
    SourceSpan  span;
};

// ===========================================================================
// IR rule (one ALLOW/DENY entry, fully expanded per role)
// ===========================================================================

struct IRRule {
    uint32_t    id = 0;          ///< sequential, stable across runs
    RuleAction  action;
    HttpMethod  method;
    std::string route;           ///< normalised pattern string
    std::string role;            ///< exactly one role per IR rule
    bool        require_auth = false;
    std::optional<std::shared_ptr<IRCondition>> condition;
    SourceSpan  span;            ///< provenance in source

    std::string to_json(int indent = 0) const;
};

// ===========================================================================
// IR field-permission rule
// ===========================================================================

struct IRFieldRule {
    uint32_t             id = 0;
    RuleAction           action;
    std::vector<IRFieldRef> fields;
    std::string          route;
    std::string          role;
    SourceSpan           span;

    std::string to_json(int indent = 0) const;
};

// ===========================================================================
// IR role definition
// ===========================================================================

struct IRRole {
    std::string              name;
    std::vector<std::string> extends_list;  ///< direct parent names
    std::vector<std::string> permissions;   ///< declared permission strings
    std::string              description;
    SourceSpan               span;

    std::string to_json(int indent = 0) const;
};

// ===========================================================================
// IR resource definition
// ===========================================================================

struct IRField {
    std::string name;
    IRType      type     = IRType::Unknown;
    bool        required = false;
    bool        is_owner_field = false;     ///< annotated with owner:
    bool        sensitive = false;          ///< password_hash / ssn etc.
    SourceSpan  span;
};

struct IRResource {
    std::string           name;
    std::vector<IRField>  fields;
    SourceSpan            span;

    const IRField* find_field(const std::string& n) const;
    std::string to_json(int indent = 0) const;
};

// ===========================================================================
// IR endpoint
// ===========================================================================

struct IREndpoint {
    std::string  route;           ///< pattern string
    bool         require_auth = false;
    bool         has_rate_limit = false;
    double       rate_limit_rate = 0.0;
    std::string  rate_limit_unit;
    std::string  description;
    SourceSpan   span;

    std::string to_json(int indent = 0) const;
};

// ===========================================================================
// IR invariant
// ===========================================================================

struct IRInvariant {
    std::string  name;
    std::shared_ptr<IRCondition> condition;
    SourceSpan   span;

    std::string to_json(int indent = 0) const;
};

// ===========================================================================
// IR ownership rule
// ===========================================================================

struct IROwnershipRule {
    std::string              owner_role;
    std::vector<std::string> actions;
    std::string              resource;
    SourceSpan               span;

    std::string to_json(int indent = 0) const;
};

// ===========================================================================
// IR module (top-level compilation unit)
// ===========================================================================

struct IRModule {
    std::string version;
    std::vector<std::string>  imports;

    std::vector<IRRole>          roles;
    std::vector<IRResource>      resources;
    std::vector<IREndpoint>      endpoints;
    std::vector<IRRule>          rules;
    std::vector<IRFieldRule>     field_rules;
    std::vector<IRInvariant>     invariants;
    std::vector<IROwnershipRule> ownership_rules;

    // Serialise the full module to a deterministic JSON string.
    std::string to_json() const;

    // Lookup helpers
    const IRRole*     find_role(const std::string& name) const;
    const IRResource* find_resource(const std::string& name) const;
    const IREndpoint* find_endpoint(const std::string& route) const;
};

// ===========================================================================
// AST → IR lowering
// ===========================================================================

class IRLowering : public ASTVisitor {
public:
    IRLowering() = default;

    /// Lower a validated AST (after semantic analysis) into an IRModule.
    IRModule lower(const Program& prog,
                   const SemanticAnalyzer& sem);

    // ASTVisitor interface
    void visit(const VersionDecl&)        override;
    void visit(const ImportDecl&)         override;
    void visit(const PolicyDecl&)         override {}
    void visit(const RoleDecl&)           override;
    void visit(const ResourceDecl&)       override;
    void visit(const EndpointDecl&)       override;
    void visit(const RuleStmt&)           override;
    void visit(const FieldPermissionStmt&) override;
    void visit(const OwnershipRule&)      override;
    void visit(const InvariantDecl&)      override;
    void visit(const TestDecl&)           override {}

private:
    IRModule   mod_;
    uint32_t   next_rule_id_ = 1;

    // Sensitive field name heuristics
    static bool is_sensitive_field(const std::string& name);
};

// ===========================================================================
// IR verifier
// ===========================================================================

struct IRVerifyResult {
    bool                     ok = true;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;

    void add_error(std::string msg)   { errors.push_back(std::move(msg)); ok = false; }
    void add_warning(std::string msg) { warnings.push_back(std::move(msg)); }
};

class IRVerifier {
public:
    /// Verify structural consistency of the IR module.
    IRVerifyResult verify(const IRModule& mod);

private:
    void check_roles(const IRModule& mod, IRVerifyResult& r);
    void check_resources(const IRModule& mod, IRVerifyResult& r);
    void check_rules(const IRModule& mod, IRVerifyResult& r);
    void check_field_rules(const IRModule& mod, IRVerifyResult& r);
    void check_invariants(const IRModule& mod, IRVerifyResult& r);
    void check_ownership(const IRModule& mod, IRVerifyResult& r);
};

} // namespace safeapi
