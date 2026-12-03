#pragma once
// safeapi/ir.hpp – Intermediate representation (stub, Milestone 3).
// The IR/codegen pipeline is not part of this milestone; this header keeps
// the compiler driver compiling while work continues.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "ast.hpp"
#include <string>
#include <vector>

namespace safeapi {

/// A flattened policy node used by the (not-yet-implemented) backend.
struct PolicyNode {
    RuleAction  action;
    HttpMethod  method;
    std::string route;
    std::string role;
    bool        require_auth = false;
};

/// Stub IR generator – collects ALLOW/DENY rules from the AST.
class IRGenerator : public ASTVisitor {
public:
    std::vector<PolicyNode> generate(const Program& prog);

    // ASTVisitor
    void visit(const PolicyDecl&)         override {}
    void visit(const ImportDecl&)          override {}
    void visit(const VersionDecl&)         override {}
    void visit(const RoleDecl&)            override {}
    void visit(const ResourceDecl&)        override {}
    void visit(const EndpointDecl&)        override {}
    void visit(const OwnershipRule&)       override {}
    void visit(const InvariantDecl&)       override {}
    void visit(const TestDecl&)            override {}
    void visit(const FieldPermissionStmt&) override {}
    void visit(const RuleStmt& r)         override;

private:
    std::vector<PolicyNode> nodes_;
};

} // namespace safeapi
