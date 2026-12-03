#pragma once
// safeapi/policy_graph.hpp – Security Policy Interaction Graph (SPIG).
// C++20 | SafeAPI compiler – Milestone 5

#include "typed_ir.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace safeapi {

// ===========================================================================
// Graph node types
// ===========================================================================

enum class NodeKind {
    Role,
    Resource,
    Field,
    Endpoint,
    Rule,
};

std::string_view node_kind_name(NodeKind k);

struct GraphNode {
    uint32_t    id;
    NodeKind    kind;
    std::string name;       ///< human-readable identifier
    std::string label;      ///< optional display label
    SourceSpan  span;
};

// ===========================================================================
// Graph edge types
// ===========================================================================

enum class EdgeKind {
    Inherits,           ///< Role → Role (EXTENDS)
    HasField,           ///< Resource → Field
    Allows,             ///< Rule/Role → Endpoint (ALLOW rule)
    Denies,             ///< Rule/Role → Endpoint (DENY rule)
    Owns,               ///< Role → Resource (OWNER rule)
    FieldRead,          ///< Role → Field (ALLOW FIELD)
    FieldWrite,         ///< Role → Field (ALLOW FIELD + write method)
    FieldDeny,          ///< Role → Field (DENY FIELD)
    OverlapsWith,       ///< Endpoint → Endpoint (route pattern overlap)
    DependsOn,          ///< Role propagates permissions through inheritance
};

std::string_view edge_kind_name(EdgeKind k);

struct GraphEdge {
    uint32_t from;
    uint32_t to;
    EdgeKind kind;
    std::string label;  ///< e.g. HTTP method for Allows/Denies edges
};

// ===========================================================================
// PolicyGraph
// ===========================================================================

class PolicyGraph {
public:
    explicit PolicyGraph() = default;

    /// Build the graph from a verified IR module.
    void build(const IRModule& mod);

    // -----------------------------------------------------------------------
    // Node/edge accessors
    // -----------------------------------------------------------------------
    const std::vector<GraphNode>& nodes() const { return nodes_; }
    const std::vector<GraphEdge>& edges() const { return edges_; }

    uint32_t find_node(const std::string& name, NodeKind kind) const;
    const GraphNode* node_by_id(uint32_t id) const;

    // -----------------------------------------------------------------------
    // Graph algorithms
    // -----------------------------------------------------------------------

    /// All ancestors of a role (direct + transitive via EXTENDS).
    std::vector<std::string> role_ancestors(const std::string& role) const;

    /// All roles that inherit from `role` (direct + transitive).
    std::vector<std::string> role_descendants(const std::string& role) const;

    /// Effective permission set for a role (own + all inherited).
    std::unordered_set<std::string> effective_permissions(const std::string& role) const;

    /// Returns true if `role` (or any ancestor) can reach `endpoint` via ALLOW.
    bool can_access(const std::string& role,
                    const std::string& endpoint_route,
                    HttpMethod         method) const;

    /// Detect cycles in the role inheritance graph.
    /// Returns sets of cycles (each cycle is a list of role names).
    std::vector<std::vector<std::string>> detect_role_cycles() const;

    /// Detect overlapping route patterns.
    /// Returns pairs of (routeA, routeB) that could match the same URL.
    std::vector<std::pair<std::string, std::string>> detect_overlapping_routes() const;

    /// Impact analysis: which endpoints/fields are reachable from a role.
    struct ImpactSet {
        std::vector<std::string> endpoints;
        std::vector<std::string> fields;
        std::vector<std::string> resources;
    };
    ImpactSet impact_of_role(const std::string& role) const;

    // -----------------------------------------------------------------------
    // JSON export
    // -----------------------------------------------------------------------
    std::string to_json() const;

private:
    std::vector<GraphNode> nodes_;
    std::vector<GraphEdge> edges_;
    uint32_t               next_id_ = 1;

    // Adjacency for fast lookups
    std::unordered_map<uint32_t, std::vector<uint32_t>> adj_out_;  ///< id → [neighbour ids]
    std::unordered_map<uint32_t, std::vector<uint32_t>> adj_in_;

    // Index: (name, kind) → node id
    std::unordered_map<std::string, uint32_t> index_;

    // -----------------------------------------------------------------------
    // Build helpers
    // -----------------------------------------------------------------------
    uint32_t add_node(NodeKind kind, const std::string& name,
                      const std::string& label = "", SourceSpan span = {});
    void     add_edge(uint32_t from, uint32_t to, EdgeKind kind,
                      const std::string& label = "");

    void build_roles(const IRModule& mod);
    void build_resources(const IRModule& mod);
    void build_endpoints(const IRModule& mod);
    void build_rules(const IRModule& mod);
    void build_field_rules(const IRModule& mod);
    void build_ownership(const IRModule& mod);
    void build_overlap_edges(const IRModule& mod);

    static std::string node_key(const std::string& name, NodeKind kind);
    static bool routes_overlap(const std::string& a, const std::string& b);

    // DFS helper for cycle detection
    bool dfs_cycle(uint32_t node,
                   std::unordered_set<uint32_t>& visited,
                   std::unordered_set<uint32_t>& in_stack,
                   std::vector<uint32_t>&        path,
                   std::vector<std::vector<std::string>>& cycles) const;

    // Reachability
    std::unordered_set<uint32_t> reachable_from(uint32_t start, EdgeKind kind) const;
};

} // namespace safeapi
