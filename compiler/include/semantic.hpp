#pragma once
// safeapi/semantic.hpp – Full semantic analysis pass.
// C++20 | SafeAPI compiler – Milestone 4

#include "ast.hpp"
#include "diagnostic.hpp"

#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace safeapi {

// ===========================================================================
// Semantic error codes (stable identifiers for tooling / documentation)
// ===========================================================================
//
// Naming convention:  E<NNN>  = error,  W<NNN>  = warning
//
//   E001  duplicate declaration
//   E002  undefined symbol
//   E003  circular role inheritance
//   E004  invalid field type
//   E005  invalid HTTP method in rule (lexer handles most of this)
//   E006  duplicate field inside RESOURCE
//   E007  rate-limit value must be positive
//   E008  invalid import path (empty or not *.safe)
//   E009  undefined role reference
//   E010  undefined resource reference (ownership / field rules)
//   E011  undefined field reference (field permission)
//   E012  duplicate policy declaration
//   E013  duplicate invariant declaration
//   E014  self-extending role
//   W001  duplicate VERSION
//   W002  role used before its declaration (likely OK but worth noting)
//   W003  IMPORT: file resolution skipped (link-time)

// ===========================================================================
// Symbol tables
// ===========================================================================

/// Information stored for every declared role.
struct RoleInfo {
    std::string              name;
    SourceSpan               decl_span;
    std::vector<std::string> extends_list;  ///< parent role names
    std::vector<SourceSpan>  extends_spans; ///< spans of each parent name
};

/// Information stored for every declared resource.
struct ResourceInfo {
    std::string                        name;
    SourceSpan                         decl_span;
    std::unordered_map<std::string, SourceSpan> fields; ///< field name → type span
    std::unordered_map<std::string, std::string> field_types; ///< field name → type
};

/// Information stored for every declared endpoint.
struct EndpointInfo {
    RoutePattern route;
    SourceSpan   decl_span;
};

// ===========================================================================
// ExprChecker – validates an expression tree
// ===========================================================================

/// Validates expression trees in conditions/invariants and reports problems.
class ExprChecker : public ExprVisitor {
public:
    ExprChecker(DiagnosticEngine& diag,
                const std::unordered_set<std::string>& roles,
                const std::unordered_map<std::string, ResourceInfo>& resources)
        : diag_(diag), roles_(roles), resources_(resources) {}

    void check(const Expr* expr) {
        if (expr) expr->accept(*this);
    }

    // ExprVisitor
    void visit(const LiteralExpr&)           override {}  // always valid
    void visit(const GroupExpr& g)           override { check(g.inner.get()); }
    void visit(const UnaryExpr& u)           override { check(u.operand.get()); }

    void visit(const AttributeExpr& a)       override;
    void visit(const FunctionCallExpr& f)    override;
    void visit(const BinaryExpr& b)          override;

private:
    DiagnosticEngine&                                          diag_;
    const std::unordered_set<std::string>&                    roles_;
    const std::unordered_map<std::string, ResourceInfo>&       resources_;

    // Known built-in request attributes
    static constexpr std::string_view kRequestRoot = "request";
    // Known built-in functions
    static bool is_builtin_function(const std::string& name);
};

// ===========================================================================
// SemanticAnalyzer
// ===========================================================================

class SemanticAnalyzer : public ASTVisitor {
public:
    explicit SemanticAnalyzer(DiagnosticEngine& diag) : diag_(diag) {}

    // -----------------------------------------------------------------------
    // Main entry point
    // -----------------------------------------------------------------------

    /// Run a two-pass analysis over the parsed program.
    /// Pass 1: collect all declarations into symbol tables.
    /// Pass 2: validate cross-references, inheritance, field refs, etc.
    void analyze(const Program& prog);

    // -----------------------------------------------------------------------
    // ASTVisitor interface (used during analysis passes)
    // -----------------------------------------------------------------------
    void visit(const PolicyDecl&)         override;
    void visit(const ImportDecl&)         override;
    void visit(const VersionDecl&)        override;
    void visit(const RoleDecl&)           override;
    void visit(const ResourceDecl&)       override;
    void visit(const EndpointDecl&)       override;
    void visit(const RuleStmt&)           override;
    void visit(const FieldPermissionStmt&) override;
    void visit(const OwnershipRule&)      override;
    void visit(const InvariantDecl&)      override;
    void visit(const TestDecl&)           override;

    // -----------------------------------------------------------------------
    // Query helpers
    // -----------------------------------------------------------------------
    const std::unordered_map<std::string, RoleInfo>&     role_table()     const { return role_table_; }
    const std::unordered_map<std::string, ResourceInfo>& resource_table() const { return resource_table_; }
    bool has_errors() const { return diag_.has_errors(); }

private:
    DiagnosticEngine& diag_;

    // -----------------------------------------------------------------------
    // Symbol tables (populated in pass 1)
    // -----------------------------------------------------------------------
    std::unordered_map<std::string, RoleInfo>       role_table_;
    std::unordered_map<std::string, ResourceInfo>   resource_table_;
    std::unordered_map<std::string, EndpointInfo>   endpoint_table_;
    std::unordered_map<std::string, SourceSpan>     policy_table_;
    std::unordered_map<std::string, SourceSpan>     invariant_table_;
    std::unordered_set<std::string>                 import_paths_;

    // Convenience sets derived from tables (populated alongside tables)
    std::unordered_set<std::string> roles_;     ///< all declared role names
    std::unordered_set<std::string> resources_; ///< all declared resource names

    // Misc state
    bool version_seen_ = false;
    bool in_pass1_     = false; ///< true during declaration-collection pass

    // -----------------------------------------------------------------------
    // Pass 1 helpers
    // -----------------------------------------------------------------------
    void pass1_collect(const Program& prog);

    // -----------------------------------------------------------------------
    // Pass 2 helpers
    // -----------------------------------------------------------------------
    void pass2_validate(const Program& prog);
    void check_role_inheritance();
    bool detect_cycle(const std::string& start,
                      std::unordered_set<std::string>& visited,
                      std::unordered_set<std::string>& in_stack,
                      std::vector<std::string>& cycle_path);

    void check_roles_exist(const std::vector<std::string>& role_names,
                           const std::vector<SourceSpan>&  role_spans,
                           const SourceSpan& stmt_span);

    void check_resource_exists(const std::string& name, const SourceSpan& span);

    void check_expr(const Expr* expr);

    // Valid field types per the language spec
    static bool is_valid_field_type(const std::string& t);
    // Valid rate-limit units
    static bool is_valid_time_unit(const std::string& u);
};

} // namespace safeapi
