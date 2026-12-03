// safeapi/semantic.cpp – Semantic analysis implementation.
// C++20 | SafeAPI compiler – Milestone 4
//
// Error codes:
//   E001 duplicate declaration
//   E002 undefined symbol
//   E003 circular role inheritance
//   E004 invalid field type
//   E006 duplicate field inside RESOURCE
//   E007 rate-limit value must be positive
//   E008 invalid import path
//   E009 undefined role reference
//   E010 undefined resource reference
//   E011 undefined field reference
//   E012 duplicate policy declaration
//   E013 duplicate invariant declaration
//   E014 self-extending role
//   W001 duplicate VERSION
//   W002 role used before declaration

#include "semantic.hpp"
#include <algorithm>
#include <format>

namespace safeapi {

// ===========================================================================
// Helpers
// ===========================================================================

static const std::unordered_set<std::string> kValidFieldTypes = {
    "string", "number", "boolean", "date", "array", "object",
    // capitalised aliases that appear in some examples
    "String", "Number", "Boolean", "Date", "Array", "Object",
};

static const std::unordered_set<std::string> kValidTimeUnits = {
    "SECOND", "MINUTE", "HOUR", "DAY",
    "second", "minute", "hour", "day",
};

bool SemanticAnalyzer::is_valid_field_type(const std::string& t) {
    return kValidFieldTypes.count(t) > 0;
}

bool SemanticAnalyzer::is_valid_time_unit(const std::string& u) {
    return kValidTimeUnits.count(u) > 0;
}

// ===========================================================================
// Top-level entry point: two-pass analysis
// ===========================================================================

void SemanticAnalyzer::analyze(const Program& prog) {
    // Pass 1 – collect all declarations into symbol tables
    pass1_collect(prog);

    // Pass 2 – validate cross-references and constraints
    pass2_validate(prog);
}

// ===========================================================================
// Pass 1 – Declaration collection
// ===========================================================================

void SemanticAnalyzer::pass1_collect(const Program& prog) {
    in_pass1_ = true;
    for (const auto& stmt : prog.statements) {
        stmt->accept(*this);
    }
    in_pass1_ = false;
}

// ===========================================================================
// Pass 2 – Validation
// ===========================================================================

void SemanticAnalyzer::pass2_validate(const Program& prog) {
    // 1. Check role inheritance graph for cycles + undefined parents
    check_role_inheritance();

    // 2. Validate each node's cross-references
    in_pass1_ = false;
    for (const auto& stmt : prog.statements) {
        stmt->accept(*this);
    }
}

// ===========================================================================
// ASTVisitor dispatch
// ===========================================================================
// The same visitor methods handle both passes by checking `in_pass1_`.

void SemanticAnalyzer::visit(const VersionDecl& v) {
    if (in_pass1_) {
        if (version_seen_) {
            diag_.warning(v.span,
                "[W001] duplicate VERSION declaration – only the first is used",
                "remove the extra VERSION");
        }
        version_seen_ = true;
        return;
    }
    // nothing extra needed in pass2
}

void SemanticAnalyzer::visit(const ImportDecl& imp) {
    if (!in_pass1_) return;

    const std::string& path = imp.path;
    if (path.empty()) {
        diag_.error(imp.span,
            "[E008] import path must not be empty",
            "provide a valid *.safe file path");
        return;
    }
    // Must end with .safe (or be a bare name – we only require non-empty)
    if (path.size() >= 5) {
        auto ext = path.substr(path.size() - 5);
        if (ext != ".safe") {
            diag_.warning(imp.span,
                std::format("[W003] import '{}' does not end with '.safe'; "
                            "file resolution is deferred to link time", path));
        }
    }
    import_paths_.insert(path);
}

void SemanticAnalyzer::visit(const PolicyDecl& p) {
    if (!in_pass1_) return;

    auto [it, inserted] = policy_table_.emplace(p.name, p.span);
    if (!inserted) {
        diag_.error(p.span,
            std::format("[E012] policy '{}' already declared", p.name),
            "remove the duplicate POLICY declaration")
             .add_related(it->second, "first declared here");
    }
}

void SemanticAnalyzer::visit(const RoleDecl& r) {
    if (in_pass1_) {
        // --- Pass 1: register the role ---
        auto [it, inserted] = role_table_.emplace(r.name, RoleInfo{
            r.name, r.span, r.extends_list, r.extends_spans
        });
        if (!inserted) {
            diag_.error(r.span,
                std::format("[E001] role '{}' already declared", r.name),
                "remove the duplicate ROLE declaration")
                 .add_related(it->second.decl_span, "first declared here");
        }
        roles_.insert(r.name);

        // Check for self-extension immediately
        for (std::size_t i = 0; i < r.extends_list.size(); ++i) {
            if (r.extends_list[i] == r.name) {
                diag_.error(r.extends_spans[i],
                    std::format("[E014] role '{}' cannot extend itself", r.name),
                    "remove the self-referential EXTENDS");
            }
        }
        return;
    }

    // --- Pass 2: validate parent references ---
    const RoleInfo& info = role_table_.at(r.name);
    for (std::size_t i = 0; i < info.extends_list.size(); ++i) {
        const std::string& parent = info.extends_list[i];
        if (!roles_.count(parent)) {
            diag_.error(info.extends_spans[i],
                std::format("[E009] role '{}' extends undefined role '{}'",
                            r.name, parent),
                std::format("declare 'ROLE {}' before using it", parent));
        }
    }
}

void SemanticAnalyzer::visit(const ResourceDecl& r) {
    if (in_pass1_) {
        // --- Pass 1: register resource and its fields ---
        ResourceInfo info;
        info.name      = r.name;
        info.decl_span = r.span;

        // Check duplicate fields within this resource
        for (const auto& field : r.fields) {
            if (info.fields.count(field.name)) {
                diag_.error(field.name_span,
                    std::format("[E006] field '{}' declared twice in RESOURCE '{}'",
                                field.name, r.name),
                    "remove the duplicate field");
            } else {
                info.fields[field.name]      = field.type_span;
                info.field_types[field.name] = field.type;
            }

            // Validate field type
            if (!field.type.empty() && !is_valid_field_type(field.type)) {
                diag_.error(field.type_span,
                    std::format("[E004] invalid field type '{}' for field '{}'",
                                field.type, field.name),
                    "valid types: string, number, boolean, date, array, object");
            }
        }

        auto [it, inserted] = resource_table_.emplace(r.name, std::move(info));
        if (!inserted) {
            diag_.error(r.span,
                std::format("[E001] resource '{}' already declared", r.name),
                "remove the duplicate RESOURCE declaration")
                 .add_related(it->second.decl_span, "first declared here");
        }
        resources_.insert(r.name);
        return;
    }
    // Pass 2: field types already validated in pass 1; nothing extra needed.
}

void SemanticAnalyzer::visit(const EndpointDecl& ep) {
    if (in_pass1_) {
        std::string route_key = ep.route.to_string();
        endpoint_table_.emplace(route_key, EndpointInfo{ep.route, ep.span});
        // Duplicate endpoints: only warn (same route declared twice is unusual
        // but not necessarily an error in all configurations)
        return;
    }

    // Pass 2: validate rate-limit
    if (ep.rate_limit.has_value()) {
        const auto& rl = *ep.rate_limit;
        if (rl.rate <= 0.0) {
            diag_.error(rl.span,
                "[E007] rate-limit value must be a positive number",
                "use a value greater than zero");
        }
        // Unit validity is enforced by the parser; just double-check
        if (!rl.unit.empty() && !is_valid_time_unit(rl.unit)) {
            diag_.error(rl.span,
                std::format("[E007] unknown rate-limit unit '{}'", rl.unit),
                "valid units: SECOND, MINUTE, HOUR, DAY");
        }
    }
}

void SemanticAnalyzer::visit(const RuleStmt& rule) {
    if (in_pass1_) return;

    // Validate role references
    check_roles_exist(rule.roles, rule.role_spans, rule.span);

    // Validate condition expression
    if (rule.condition) {
        check_expr(rule.condition.get());
    }
}

void SemanticAnalyzer::visit(const FieldPermissionStmt& fp) {
    if (in_pass1_) return;

    // Validate role references
    check_roles_exist(fp.roles, fp.role_spans, fp.span);

    // Validate field references against known resources
    for (const auto& fa : fp.fields) {
        if (fa.resource.empty()) {
            // Field without explicit resource – we can only validate if we
            // can infer the resource from the route, which is complex.
            // Just check the field name is non-empty (parser ensures this).
            continue;
        }
        check_resource_exists(fa.resource, fa.span);
        auto res_it = resource_table_.find(fa.resource);
        if (res_it != resource_table_.end()) {
            if (!res_it->second.fields.count(fa.field)) {
                diag_.error(fa.span,
                    std::format("[E011] field '{}' does not exist in resource '{}'",
                                fa.field, fa.resource),
                    std::format("valid fields: {}",
                        [&]() {
                            std::string s;
                            for (const auto& [k, _] : res_it->second.fields)
                                s += k + ", ";
                            if (!s.empty()) s.resize(s.size() - 2);
                            return s;
                        }()));
            }
        }
    }
}

void SemanticAnalyzer::visit(const OwnershipRule& own) {
    if (in_pass1_) return;

    // Validate that the role exists
    if (!roles_.count(own.owner_role)) {
        diag_.warning(own.span,
            std::format("[W002] OWNER references undeclared role '{}'; "
                        "it may be defined in an imported file", own.owner_role));
    }

    // Validate that the resource exists
    check_resource_exists(own.resource, own.resource_span);
}

void SemanticAnalyzer::visit(const InvariantDecl& inv) {
    if (in_pass1_) {
        auto [it, inserted] = invariant_table_.emplace(inv.name, inv.span);
        if (!inserted) {
            diag_.error(inv.span,
                std::format("[E013] invariant '{}' already declared", inv.name),
                "remove the duplicate INVARIANT declaration")
                 .add_related(it->second, "first declared here");
        }
        return;
    }

    // Pass 2: validate condition expression
    if (inv.condition) {
        check_expr(inv.condition.get());
    }
}

void SemanticAnalyzer::visit(const TestDecl& test) {
    if (in_pass1_) return;

    // Validate role references in test cases
    for (const auto& tc : test.cases) {
        if (tc.as_role.has_value() && tc.as_span.has_value()) {
            const std::string& rname = *tc.as_role;
            if (!roles_.count(rname)) {
                diag_.warning(*tc.as_span,
                    std::format("[W002] test AS role '{}' is not declared; "
                                "it may be defined in an imported file", rname));
            }
        }
    }
}

// ===========================================================================
// Role-inheritance cycle detection (Tarjan-style DFS)
// ===========================================================================

void SemanticAnalyzer::check_role_inheritance() {
    std::unordered_set<std::string> visited;
    std::unordered_set<std::string> in_stack;

    for (const auto& [name, _] : role_table_) {
        if (!visited.count(name)) {
            std::vector<std::string> cycle_path;
            detect_cycle(name, visited, in_stack, cycle_path);
        }
    }
}

bool SemanticAnalyzer::detect_cycle(const std::string& node,
                                     std::unordered_set<std::string>& visited,
                                     std::unordered_set<std::string>& in_stack,
                                     std::vector<std::string>& path) {
    visited.insert(node);
    in_stack.insert(node);
    path.push_back(node);

    auto it = role_table_.find(node);
    if (it == role_table_.end()) {
        path.pop_back();
        in_stack.erase(node);
        return false;
    }

    for (std::size_t i = 0; i < it->second.extends_list.size(); ++i) {
        const std::string& parent = it->second.extends_list[i];
        const SourceSpan&  pspan  = it->second.extends_spans[i];

        if (!role_table_.count(parent)) {
            // Undefined parent – already reported in pass2 visit(RoleDecl)
            continue;
        }

        if (!visited.count(parent)) {
            if (detect_cycle(parent, visited, in_stack, path)) {
                // Cycle already reported by deeper call
                path.pop_back();
                in_stack.erase(node);
                return true;
            }
        } else if (in_stack.count(parent)) {
            // Found a cycle – reconstruct the cycle string
            std::string chain;
            bool in_cycle = false;
            for (const auto& p : path) {
                if (p == parent) in_cycle = true;
                if (in_cycle) chain += p + " → ";
            }
            chain += parent;
            diag_.error(pspan,
                std::format("[E003] circular role inheritance detected: {}", chain),
                "remove the cyclic EXTENDS reference");
            path.pop_back();
            in_stack.erase(node);
            return true;
        }
    }

    path.pop_back();
    in_stack.erase(node);
    return false;
}

// ===========================================================================
// Cross-reference helpers
// ===========================================================================

void SemanticAnalyzer::check_roles_exist(
        const std::vector<std::string>& role_names,
        const std::vector<SourceSpan>&  role_spans,
        const SourceSpan& /*stmt_span*/) {

    for (std::size_t i = 0; i < role_names.size(); ++i) {
        const std::string& rname = role_names[i];
        if (!roles_.count(rname)) {
            SourceSpan sp = (i < role_spans.size()) ? role_spans[i] : SourceSpan{};
            diag_.warning(sp,
                std::format("[W002] role '{}' is not declared; "
                            "it may be defined in an imported file", rname));
        }
    }
}

void SemanticAnalyzer::check_resource_exists(const std::string& name,
                                              const SourceSpan&  span) {
    if (!resources_.count(name)) {
        diag_.error(span,
            std::format("[E010] undefined resource '{}'", name),
            std::format("declare 'RESOURCE {}' before referencing it", name));
    }
}

void SemanticAnalyzer::check_expr(const Expr* expr) {
    if (!expr) return;
    ExprChecker checker(diag_, roles_, resource_table_);
    checker.check(expr);
}

// ===========================================================================
// ExprChecker implementation
// ===========================================================================

bool ExprChecker::is_builtin_function(const std::string& name) {
    // Known built-in method / function names (case-sensitive)
    static const std::unordered_set<std::string> kBuiltins = {
        "hasRole", "isOwner", "isAuthenticated",
        // String methods via dot-access
        "startsWith", "endsWith", "includes", "matches",
        // Request attribute helpers
        "request.path.startsWith", "request.path.endsWith",
        "request.path.includes",
    };
    return kBuiltins.count(name) > 0;
}

void ExprChecker::visit(const AttributeExpr& a) {
    // Nothing to hard-error here: attributes like request.user.id, post.authorId
    // are runtime-evaluated and we don't have full type info.
    // We only warn on clearly unknown top-level roots.
    if (a.parts.empty()) return;
    const std::string& root = a.parts[0];
    // Known roots: "request", resource names, field names
    // We allow any dotted path – the runtime will validate it.
    (void)root;
}

void ExprChecker::visit(const FunctionCallExpr& f) {
    // Validate known function names
    if (!f.name.empty() && !is_builtin_function(f.name)) {
        // Not a fatal error – could be a user-defined extension function.
        // Emit a note so the user is aware.
        diag_.note(f.name_span,
            std::format("function '{}' is not a recognized built-in; "
                        "it will be evaluated at runtime", f.name));
    }

    // Recurse into arguments
    for (const auto& arg : f.args) {
        check(arg.get());
    }
}

void ExprChecker::visit(const BinaryExpr& b) {
    check(b.lhs.get());
    check(b.rhs.get());

    // Validate that comparison operators are used on comparable types
    // (We can only do a shallow check since we don't track expression types fully)
    bool is_comparison = (b.op == TokenKind::EQUAL_EQUAL ||
                          b.op == TokenKind::NOT_EQUAL    ||
                          b.op == TokenKind::LESS          ||
                          b.op == TokenKind::LESS_EQUAL    ||
                          b.op == TokenKind::GREATER       ||
                          b.op == TokenKind::GREATER_EQUAL);

    if (is_comparison) {
        // Both sides being literals of different kinds is suspicious
        auto* llit = dynamic_cast<const LiteralExpr*>(b.lhs.get());
        auto* rlit = dynamic_cast<const LiteralExpr*>(b.rhs.get());
        if (llit && rlit && llit->kind != rlit->kind) {
            diag_.warning(b.op_span,
                "[E-compare] comparing literals of different types "
                "(e.g. string vs boolean) always evaluates to false");
        }
    }
}

} // namespace safeapi
