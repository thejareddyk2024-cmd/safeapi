// safeapi/ir.cpp – IR generator stub.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "ir.hpp"

namespace safeapi {

std::vector<PolicyNode> IRGenerator::generate(const Program& prog) {
    nodes_.clear();
    prog.accept_all(*this);
    return std::move(nodes_);
}

void IRGenerator::visit(const RuleStmt& r) {
    for (const auto& role : r.roles) {
        PolicyNode n;
        n.action  = r.action;
        n.method  = r.method;
        n.route   = r.route.to_string();
        n.role    = role;
        nodes_.push_back(std::move(n));
    }
}

} // namespace safeapi
