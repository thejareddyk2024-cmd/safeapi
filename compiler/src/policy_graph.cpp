// safeapi/policy_graph.cpp – Policy Interaction Graph implementation.
// C++20 | SafeAPI compiler – Milestone 5

#include "policy_graph.hpp"

#include <algorithm>
#include <format>
#include <sstream>
#include <unordered_map>

namespace safeapi {

// ===========================================================================
// Node/edge kind names
// ===========================================================================

std::string_view node_kind_name(NodeKind k) {
    switch (k) {
        case NodeKind::Role:     return "Role";
        case NodeKind::Resource: return "Resource";
        case NodeKind::Field:    return "Field";
        case NodeKind::Endpoint: return "Endpoint";
        case NodeKind::Rule:     return "Rule";
    }
    return "Unknown";
}

std::string_view edge_kind_name(EdgeKind k) {
    switch (k) {
        case EdgeKind::Inherits:      return "Inherits";
        case EdgeKind::HasField:      return "HasField";
        case EdgeKind::Allows:        return "Allows";
        case EdgeKind::Denies:        return "Denies";
        case EdgeKind::Owns:          return "Owns";
        case EdgeKind::FieldRead:     return "FieldRead";
        case EdgeKind::FieldWrite:    return "FieldWrite";
        case EdgeKind::FieldDeny:     return "FieldDeny";
        case EdgeKind::OverlapsWith:  return "OverlapsWith";
        case EdgeKind::DependsOn:     return "DependsOn";
    }
    return "Unknown";
}

// ===========================================================================
// Build helpers
// ===========================================================================

std::string PolicyGraph::node_key(const std::string& name, NodeKind kind) {
    return std::format("{}:{}", static_cast<int>(kind), name);
}

uint32_t PolicyGraph::add_node(NodeKind kind, const std::string& name,
                                const std::string& label, SourceSpan span) {
    std::string key = node_key(name, kind);
    auto it = index_.find(key);
    if (it != index_.end()) return it->second;

    uint32_t id = next_id_++;
    nodes_.push_back({id, kind, name, label.empty() ? name : label, span});
    index_[key] = id;
    return id;
}

void PolicyGraph::add_edge(uint32_t from, uint32_t to, EdgeKind kind,
                            const std::string& label) {
    // Avoid duplicate edges
    for (const auto& e : edges_)
        if (e.from == from && e.to == to && e.kind == kind) return;

    edges_.push_back({from, to, kind, label});
    adj_out_[from].push_back(to);
    adj_in_[to].push_back(from);
}

// ===========================================================================
// Build the full graph from an IR module
// ===========================================================================

void PolicyGraph::build(const IRModule& mod) {
    nodes_.clear();
    edges_.clear();
    adj_out_.clear();
    adj_in_.clear();
    index_.clear();
    next_id_ = 1;

    build_roles(mod);
    build_resources(mod);
    build_endpoints(mod);
    build_rules(mod);
    build_field_rules(mod);
    build_ownership(mod);
    build_overlap_edges(mod);
}

void PolicyGraph::build_roles(const IRModule& mod) {
    for (const auto& role : mod.roles) {
        uint32_t id = add_node(NodeKind::Role, role.name,
                               role.description.empty() ? role.name
                                                        : role.name + ": " + role.description,
                               role.span);
        for (const auto& parent : role.extends_list) {
            uint32_t pid = add_node(NodeKind::Role, parent, parent);
            add_edge(id, pid, EdgeKind::Inherits);
            add_edge(id, pid, EdgeKind::DependsOn);
        }
    }
}

void PolicyGraph::build_resources(const IRModule& mod) {
    for (const auto& res : mod.resources) {
        uint32_t rid = add_node(NodeKind::Resource, res.name, res.name, res.span);
        for (const auto& field : res.fields) {
            std::string fname = res.name + "." + field.name;
            uint32_t fid = add_node(NodeKind::Field, fname,
                                    std::format("{} ({}{})",
                                        field.name,
                                        ir_type_name(field.type),
                                        field.sensitive ? ", sensitive" : ""),
                                    field.span);
            add_edge(rid, fid, EdgeKind::HasField);
        }
    }
}

void PolicyGraph::build_endpoints(const IRModule& mod) {
    for (const auto& ep : mod.endpoints) {
        add_node(NodeKind::Endpoint, ep.route, ep.route, ep.span);
    }
    // Also create endpoint nodes for routes that only appear in rules
    for (const auto& rule : mod.rules) {
        add_node(NodeKind::Endpoint, rule.route, rule.route);
    }
}

void PolicyGraph::build_rules(const IRModule& mod) {
    for (const auto& rule : mod.rules) {
        uint32_t role_id = add_node(NodeKind::Role, rule.role, rule.role);
        uint32_t ep_id   = add_node(NodeKind::Endpoint, rule.route, rule.route);
        std::string label = std::format("{} {}", http_method_name(rule.method), rule.route);

        if (rule.action == RuleAction::ALLOW)
            add_edge(role_id, ep_id, EdgeKind::Allows, label);
        else
            add_edge(role_id, ep_id, EdgeKind::Denies, label);
    }
}

void PolicyGraph::build_field_rules(const IRModule& mod) {
    for (const auto& fr : mod.field_rules) {
        uint32_t role_id = add_node(NodeKind::Role, fr.role, fr.role);
        for (const auto& fref : fr.fields) {
            std::string fname = fref.resource.empty()
                                ? fref.field
                                : fref.resource + "." + fref.field;
            uint32_t fid = add_node(NodeKind::Field, fname, fname);
            if (fr.action == RuleAction::ALLOW)
                add_edge(role_id, fid, EdgeKind::FieldRead);
            else
                add_edge(role_id, fid, EdgeKind::FieldDeny);
        }
    }
}

void PolicyGraph::build_ownership(const IRModule& mod) {
    for (const auto& own : mod.ownership_rules) {
        uint32_t role_id = add_node(NodeKind::Role,     own.owner_role, own.owner_role);
        uint32_t res_id  = add_node(NodeKind::Resource, own.resource,   own.resource);
        add_edge(role_id, res_id, EdgeKind::Owns,
                 std::format("CAN {}", [&]() {
                     std::string s;
                     for (const auto& a : own.actions) s += a + ",";
                     if (!s.empty()) s.pop_back();
                     return s;
                 }()));
    }
}

// ===========================================================================
// Route overlap detection
// ===========================================================================

// Two route patterns overlap if one could match the same URL as the other.
// Simple heuristic: identical static prefix or one is a wildcard of the other.
bool PolicyGraph::routes_overlap(const std::string& a, const std::string& b) {
    if (a == b) return true;
    // One is a prefix of the other with wildcard
    auto has_wildcard = [](const std::string& s) {
        return s.find('*') != std::string::npos || s.find(':') != std::string::npos;
    };
    if (has_wildcard(a) || has_wildcard(b)) {
        // Extract static prefix and check containment
        auto static_prefix = [](const std::string& route) {
            auto pos = route.find_first_of(":*");
            if (pos == std::string::npos) return route;
            // go back to last '/'
            while (pos > 0 && route[pos - 1] != '/') --pos;
            return route.substr(0, pos);
        };
        std::string pa = static_prefix(a);
        std::string pb = static_prefix(b);
        if (!pa.empty() && !pb.empty()) {
            // overlap if one prefix is a prefix of the other
            if (pb.starts_with(pa) || pa.starts_with(pb)) return true;
        }
    }
    return false;
}

void PolicyGraph::build_overlap_edges(const IRModule& mod) {
    // Collect all routes
    std::vector<std::string> routes;
    for (const auto& ep : mod.endpoints)
        routes.push_back(ep.route);
    for (const auto& rule : mod.rules)
        if (std::find(routes.begin(), routes.end(), rule.route) == routes.end())
            routes.push_back(rule.route);

    for (std::size_t i = 0; i < routes.size(); ++i) {
        for (std::size_t j = i + 1; j < routes.size(); ++j) {
            if (routes[i] != routes[j] && routes_overlap(routes[i], routes[j])) {
                uint32_t a = add_node(NodeKind::Endpoint, routes[i], routes[i]);
                uint32_t b = add_node(NodeKind::Endpoint, routes[j], routes[j]);
                add_edge(a, b, EdgeKind::OverlapsWith);
            }
        }
    }
}

// ===========================================================================
// Graph accessors
// ===========================================================================

uint32_t PolicyGraph::find_node(const std::string& name, NodeKind kind) const {
    auto it = index_.find(node_key(name, kind));
    return (it != index_.end()) ? it->second : 0;
}

const GraphNode* PolicyGraph::node_by_id(uint32_t id) const {
    for (const auto& n : nodes_)
        if (n.id == id) return &n;
    return nullptr;
}

// ===========================================================================
// Graph algorithms
// ===========================================================================

std::vector<std::string> PolicyGraph::role_ancestors(const std::string& role) const {
    std::vector<std::string> result;
    std::unordered_set<uint32_t> visited;
    uint32_t start = find_node(role, NodeKind::Role);
    if (!start) return result;

    // BFS along Inherits edges
    std::vector<uint32_t> queue = {start};
    visited.insert(start);
    while (!queue.empty()) {
        uint32_t cur = queue.back(); queue.pop_back();
        auto it = adj_out_.find(cur);
        if (it == adj_out_.end()) continue;
        for (uint32_t nbr : it->second) {
            // Check edge kind is Inherits
            for (const auto& e : edges_) {
                if (e.from == cur && e.to == nbr && e.kind == EdgeKind::Inherits) {
                    if (!visited.count(nbr)) {
                        visited.insert(nbr);
                        const GraphNode* n = node_by_id(nbr);
                        if (n && n->kind == NodeKind::Role && n->name != role)
                            result.push_back(n->name);
                        queue.push_back(nbr);
                    }
                    break;
                }
            }
        }
    }
    return result;
}

std::vector<std::string> PolicyGraph::role_descendants(const std::string& role) const {
    std::vector<std::string> result;
    std::unordered_set<uint32_t> visited;
    uint32_t start = find_node(role, NodeKind::Role);
    if (!start) return result;

    // BFS along Inherits edges (reversed: from → to means "extends",
    // so descendants are nodes that have this node in their "to" set)
    std::vector<uint32_t> queue = {start};
    visited.insert(start);
    while (!queue.empty()) {
        uint32_t cur = queue.back(); queue.pop_back();
        auto it = adj_in_.find(cur);
        if (it == adj_in_.end()) continue;
        for (uint32_t nbr : it->second) {
            for (const auto& e : edges_) {
                if (e.from == nbr && e.to == cur && e.kind == EdgeKind::Inherits) {
                    if (!visited.count(nbr)) {
                        visited.insert(nbr);
                        const GraphNode* n = node_by_id(nbr);
                        if (n && n->kind == NodeKind::Role && n->name != role)
                            result.push_back(n->name);
                        queue.push_back(nbr);
                    }
                    break;
                }
            }
        }
    }
    return result;
}

std::unordered_set<std::string> PolicyGraph::effective_permissions(
        const std::string& role) const {
    std::unordered_set<std::string> perms;
    // Own permissions + all ancestor permissions would come from IRModule,
    // but the graph doesn't store permission strings.
    // We represent what we know: which endpoints the role (and ancestors) can access.
    auto ancestors = role_ancestors(role);
    ancestors.push_back(role);
    for (const auto& r : ancestors) {
        uint32_t rid = find_node(r, NodeKind::Role);
        if (!rid) continue;
        auto it = adj_out_.find(rid);
        if (it == adj_out_.end()) continue;
        for (uint32_t nbr : it->second) {
            for (const auto& e : edges_) {
                if (e.from == rid && e.to == nbr && e.kind == EdgeKind::Allows) {
                    const GraphNode* n = node_by_id(nbr);
                    if (n) perms.insert(e.label);
                    break;
                }
            }
        }
    }
    return perms;
}

bool PolicyGraph::can_access(const std::string& role,
                               const std::string& endpoint_route,
                               HttpMethod         method) const {
    auto ancestors = role_ancestors(role);
    ancestors.push_back(role);
    std::string label_prefix = std::string(http_method_name(method));
    for (const auto& r : ancestors) {
        uint32_t rid = find_node(r, NodeKind::Role);
        if (!rid) continue;
        for (const auto& e : edges_) {
            if (e.from == rid && e.kind == EdgeKind::Allows) {
                const GraphNode* n = node_by_id(e.to);
                if (n && (n->name == endpoint_route || routes_overlap(n->name, endpoint_route))) {
                    if (e.label.find(label_prefix) != std::string::npos ||
                        e.label.find("*") != std::string::npos)
                        return true;
                }
            }
        }
    }
    return false;
}

// Cycle detection using DFS
bool PolicyGraph::dfs_cycle(uint32_t node,
                             std::unordered_set<uint32_t>& visited,
                             std::unordered_set<uint32_t>& in_stack,
                             std::vector<uint32_t>& path,
                             std::vector<std::vector<std::string>>& cycles) const {
    visited.insert(node);
    in_stack.insert(node);
    path.push_back(node);

    auto it = adj_out_.find(node);
    if (it != adj_out_.end()) {
        for (uint32_t nbr : it->second) {
            // Only follow Inherits edges for cycle detection
            bool is_inherits = false;
            for (const auto& e : edges_)
                if (e.from == node && e.to == nbr && e.kind == EdgeKind::Inherits)
                    { is_inherits = true; break; }
            if (!is_inherits) continue;

            const GraphNode* nbr_node = node_by_id(nbr);
            if (!nbr_node || nbr_node->kind != NodeKind::Role) continue;

            if (!visited.count(nbr)) {
                if (dfs_cycle(nbr, visited, in_stack, path, cycles)) {
                    path.pop_back();
                    in_stack.erase(node);
                    return true;
                }
            } else if (in_stack.count(nbr)) {
                // Found a cycle – extract it
                std::vector<std::string> cycle;
                bool in = false;
                for (uint32_t p : path) {
                    if (p == nbr) in = true;
                    if (in) {
                        const GraphNode* pn = node_by_id(p);
                        if (pn) cycle.push_back(pn->name);
                    }
                }
                cycle.push_back(node_by_id(nbr)->name);
                cycles.push_back(std::move(cycle));
                path.pop_back();
                in_stack.erase(node);
                return true;
            }
        }
    }
    path.pop_back();
    in_stack.erase(node);
    return false;
}

std::vector<std::vector<std::string>> PolicyGraph::detect_role_cycles() const {
    std::vector<std::vector<std::string>> cycles;
    std::unordered_set<uint32_t> visited;
    std::unordered_set<uint32_t> in_stack;
    std::vector<uint32_t> path;

    for (const auto& node : nodes_) {
        if (node.kind == NodeKind::Role && !visited.count(node.id)) {
            dfs_cycle(node.id, visited, in_stack, path, cycles);
        }
    }
    return cycles;
}

std::vector<std::pair<std::string, std::string>>
PolicyGraph::detect_overlapping_routes() const {
    std::vector<std::pair<std::string, std::string>> result;
    for (const auto& e : edges_) {
        if (e.kind == EdgeKind::OverlapsWith) {
            const GraphNode* a = node_by_id(e.from);
            const GraphNode* b = node_by_id(e.to);
            if (a && b) result.emplace_back(a->name, b->name);
        }
    }
    return result;
}

std::unordered_set<uint32_t> PolicyGraph::reachable_from(
        uint32_t start, EdgeKind kind) const {
    std::unordered_set<uint32_t> visited;
    std::vector<uint32_t> queue = {start};
    visited.insert(start);
    while (!queue.empty()) {
        uint32_t cur = queue.back(); queue.pop_back();
        auto it = adj_out_.find(cur);
        if (it == adj_out_.end()) continue;
        for (uint32_t nbr : it->second) {
            bool matched = false;
            for (const auto& e : edges_)
                if (e.from == cur && e.to == nbr && e.kind == kind)
                    { matched = true; break; }
            if (matched && !visited.count(nbr)) {
                visited.insert(nbr);
                queue.push_back(nbr);
            }
        }
    }
    return visited;
}

PolicyGraph::ImpactSet PolicyGraph::impact_of_role(const std::string& role) const {
    ImpactSet impact;
    auto ancestors = role_ancestors(role);
    ancestors.push_back(role);
    std::unordered_set<std::string> ep_seen, field_seen, res_seen;

    for (const auto& r : ancestors) {
        uint32_t rid = find_node(r, NodeKind::Role);
        if (!rid) continue;
        for (const auto& e : edges_) {
            if (e.from != rid) continue;
            const GraphNode* target = node_by_id(e.to);
            if (!target) continue;
            if ((e.kind == EdgeKind::Allows || e.kind == EdgeKind::Denies) &&
                target->kind == NodeKind::Endpoint) {
                if (!ep_seen.count(target->name)) {
                    impact.endpoints.push_back(target->name);
                    ep_seen.insert(target->name);
                }
            } else if ((e.kind == EdgeKind::FieldRead || e.kind == EdgeKind::FieldWrite) &&
                       target->kind == NodeKind::Field) {
                if (!field_seen.count(target->name)) {
                    impact.fields.push_back(target->name);
                    field_seen.insert(target->name);
                }
            } else if (e.kind == EdgeKind::Owns && target->kind == NodeKind::Resource) {
                if (!res_seen.count(target->name)) {
                    impact.resources.push_back(target->name);
                    res_seen.insert(target->name);
                }
            }
        }
    }
    return impact;
}

// ===========================================================================
// JSON export
// ===========================================================================

static std::string escape_json(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"')  out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out += c;
    }
    return out;
}

std::string PolicyGraph::to_json() const {
    std::ostringstream o;
    o << "{\n  \"nodes\": [\n";
    bool first = true;
    for (const auto& n : nodes_) {
        if (!first) o << ",\n";
        o << "    {\"id\": " << n.id
          << ", \"kind\": \"" << node_kind_name(n.kind) << "\""
          << ", \"name\": \""  << escape_json(n.name)  << "\""
          << ", \"label\": \"" << escape_json(n.label) << "\""
          << "}";
        first = false;
    }
    o << "\n  ],\n  \"edges\": [\n";
    first = true;
    for (const auto& e : edges_) {
        if (!first) o << ",\n";
        o << "    {\"from\": " << e.from
          << ", \"to\": "   << e.to
          << ", \"kind\": \"" << edge_kind_name(e.kind) << "\""
          << ", \"label\": \"" << escape_json(e.label) << "\""
          << "}";
        first = false;
    }
    o << "\n  ]\n}\n";
    return o.str();
}

} // namespace safeapi
