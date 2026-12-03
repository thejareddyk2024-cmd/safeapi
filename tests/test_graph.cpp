// tests/test_graph.cpp – Unit tests for the Policy Interaction Graph (SPIG).
// C++20 | SafeAPI compiler – Milestone 5

#include <catch2/catch_test_macros.hpp>

#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"
#include "typed_ir.hpp"
#include "policy_graph.hpp"
#include "source_file.hpp"

#include <algorithm>
#include <string>

using namespace safeapi;

// ---------------------------------------------------------------------------
// Helper: parse + lower + build graph
// ---------------------------------------------------------------------------

struct GraphResult {
    SourceFile       sf;
    DiagnosticEngine diag;
    Program          prog;
    IRModule         mod;
    PolicyGraph      graph;

    explicit GraphResult(const std::string& src)
        : sf(SourceFile::from_string(src, "test.safe")),
          diag(sf) {
        Lexer  lex(sf, diag);
        Parser par(lex.tokenize(), diag);
        prog = par.parse();
        SemanticAnalyzer sem(diag);
        sem.analyze(prog);
        IRLowering lower;
        mod = lower.lower(prog, sem);
        graph.build(mod);
    }

    bool ok() const { return !diag.has_errors(); }
};

// ---------------------------------------------------------------------------
// 1. Node presence
// ---------------------------------------------------------------------------

TEST_CASE("Graph: role nodes are present", "[graph]") {
    GraphResult r(
        "ROLE guest\n"
        "ROLE user EXTENDS guest\n"
        "ROLE admin EXTENDS user\n"
    );
    REQUIRE(r.ok());
    REQUIRE(r.graph.find_node("guest", NodeKind::Role) != 0);
    REQUIRE(r.graph.find_node("user",  NodeKind::Role) != 0);
    REQUIRE(r.graph.find_node("admin", NodeKind::Role) != 0);
}

TEST_CASE("Graph: resource and field nodes are present", "[graph]") {
    GraphResult r(
        "RESOURCE User { id: string\n name: string }\n"
    );
    REQUIRE(r.ok());
    REQUIRE(r.graph.find_node("User",      NodeKind::Resource) != 0);
    REQUIRE(r.graph.find_node("User.id",   NodeKind::Field)    != 0);
    REQUIRE(r.graph.find_node("User.name", NodeKind::Field)    != 0);
}

TEST_CASE("Graph: endpoint nodes created from rules", "[graph]") {
    GraphResult r(
        "ROLE admin\n"
        "ALLOW GET /users ROLE admin\n"
    );
    REQUIRE(r.ok());
    REQUIRE(r.graph.find_node("/users", NodeKind::Endpoint) != 0);
}

TEST_CASE("Graph: endpoint nodes created from API declarations", "[graph]") {
    GraphResult r(
        "API /login {\n"
        "    RATE_LIMIT 5 PER MINUTE\n"
        "}\n"
    );
    REQUIRE(r.ok());
    REQUIRE(r.graph.find_node("/login", NodeKind::Endpoint) != 0);
}

// ---------------------------------------------------------------------------
// 2. Edge kinds
// ---------------------------------------------------------------------------

TEST_CASE("Graph: Inherits edge from child to parent role", "[graph]") {
    GraphResult r(
        "ROLE user\n"
        "ROLE admin EXTENDS user\n"
    );
    REQUIRE(r.ok());
    const auto& edges = r.graph.edges();
    bool found = false;
    for (const auto& e : edges) {
        const auto* from = r.graph.node_by_id(e.from);
        const auto* to   = r.graph.node_by_id(e.to);
        if (from && to &&
            from->name == "admin" && to->name == "user" &&
            e.kind == EdgeKind::Inherits) {
            found = true; break;
        }
    }
    REQUIRE(found);
}

TEST_CASE("Graph: Allows edge from role to endpoint", "[graph]") {
    GraphResult r(
        "ROLE admin\n"
        "ALLOW GET /dashboard ROLE admin\n"
    );
    REQUIRE(r.ok());
    bool found = false;
    for (const auto& e : r.graph.edges()) {
        const auto* from = r.graph.node_by_id(e.from);
        const auto* to   = r.graph.node_by_id(e.to);
        if (from && to &&
            from->name == "admin" && to->name == "/dashboard" &&
            e.kind == EdgeKind::Allows) {
            found = true; break;
        }
    }
    REQUIRE(found);
}

TEST_CASE("Graph: Denies edge for DENY rules", "[graph]") {
    GraphResult r(
        "ROLE guest\n"
        "DENY DELETE /users ROLE guest\n"
    );
    REQUIRE(r.ok());
    bool found = false;
    for (const auto& e : r.graph.edges()) {
        const auto* from = r.graph.node_by_id(e.from);
        const auto* to   = r.graph.node_by_id(e.to);
        if (from && to &&
            from->name == "guest" && to->name == "/users" &&
            e.kind == EdgeKind::Denies) {
            found = true; break;
        }
    }
    REQUIRE(found);
}

TEST_CASE("Graph: HasField edges from resource to fields", "[graph]") {
    GraphResult r("RESOURCE Doc { title: string\n body: string }\n");
    REQUIRE(r.ok());
    bool has_title = false, has_body = false;
    for (const auto& e : r.graph.edges()) {
        const auto* from = r.graph.node_by_id(e.from);
        const auto* to   = r.graph.node_by_id(e.to);
        if (from && to && from->name == "Doc" && e.kind == EdgeKind::HasField) {
            if (to->name == "Doc.title") has_title = true;
            if (to->name == "Doc.body")  has_body  = true;
        }
    }
    REQUIRE(has_title);
    REQUIRE(has_body);
}

TEST_CASE("Graph: Owns edge from role to resource", "[graph]") {
    GraphResult r(
        "ROLE user\n"
        "RESOURCE Post { id: string }\n"
        "OWNER user CAN read, write ON Post\n"
    );
    REQUIRE(r.ok());
    bool found = false;
    for (const auto& e : r.graph.edges()) {
        const auto* from = r.graph.node_by_id(e.from);
        const auto* to   = r.graph.node_by_id(e.to);
        if (from && to &&
            from->name == "user" && to->name == "Post" &&
            e.kind == EdgeKind::Owns) {
            found = true; break;
        }
    }
    REQUIRE(found);
}

// ---------------------------------------------------------------------------
// 3. Role ancestry
// ---------------------------------------------------------------------------

TEST_CASE("Graph: role_ancestors returns direct parent", "[graph]") {
    GraphResult r(
        "ROLE guest\n"
        "ROLE user EXTENDS guest\n"
    );
    REQUIRE(r.ok());
    auto anc = r.graph.role_ancestors("user");
    REQUIRE(std::find(anc.begin(), anc.end(), "guest") != anc.end());
}

TEST_CASE("Graph: role_ancestors returns transitive ancestors", "[graph]") {
    GraphResult r(
        "ROLE guest\n"
        "ROLE user EXTENDS guest\n"
        "ROLE admin EXTENDS user\n"
    );
    REQUIRE(r.ok());
    auto anc = r.graph.role_ancestors("admin");
    REQUIRE(std::find(anc.begin(), anc.end(), "user")  != anc.end());
    REQUIRE(std::find(anc.begin(), anc.end(), "guest") != anc.end());
}

TEST_CASE("Graph: role_descendants works correctly", "[graph]") {
    GraphResult r(
        "ROLE base\n"
        "ROLE mid EXTENDS base\n"
        "ROLE top EXTENDS mid\n"
    );
    REQUIRE(r.ok());
    auto desc = r.graph.role_descendants("base");
    REQUIRE(std::find(desc.begin(), desc.end(), "mid") != desc.end());
    REQUIRE(std::find(desc.begin(), desc.end(), "top") != desc.end());
}

// ---------------------------------------------------------------------------
// 4. Cycle detection
// ---------------------------------------------------------------------------

TEST_CASE("Graph: no cycles in acyclic role graph", "[graph]") {
    GraphResult r(
        "ROLE a\n"
        "ROLE b EXTENDS a\n"
        "ROLE c EXTENDS b\n"
    );
    REQUIRE(r.ok());
    auto cycles = r.graph.detect_role_cycles();
    REQUIRE(cycles.empty());
}

TEST_CASE("Graph: direct self-cycle is detected", "[graph]") {
    // Self-inheritance is caught by semantic analysis (E014),
    // but the graph should still detect the cycle
    // We need to bypass semantic to test the graph directly
    GraphResult r("ROLE a\nROLE b\n");  // clean start
    REQUIRE(r.ok());

    // Manually add a cycle by manipulating the IR and rebuilding
    IRModule& mod = r.mod;
    mod.roles[0].extends_list.push_back("b");  // a extends b
    mod.roles[1].extends_list.push_back("a");  // b extends a
    PolicyGraph g;
    g.build(mod);
    auto cycles = g.detect_role_cycles();
    REQUIRE_FALSE(cycles.empty());
}

// ---------------------------------------------------------------------------
// 5. Route overlap detection
// ---------------------------------------------------------------------------

TEST_CASE("Graph: overlapping routes detected", "[graph]") {
    GraphResult r(
        "ROLE admin\n"
        "ALLOW GET /users ROLE admin\n"
        "ALLOW GET /users/:id ROLE admin\n"
    );
    REQUIRE(r.ok());
    auto overlaps = r.graph.detect_overlapping_routes();
    bool found = false;
    for (const auto& [a, b] : overlaps) {
        if ((a == "/users" && b.find("/users") != std::string::npos) ||
            (b == "/users" && a.find("/users") != std::string::npos))
            found = true;
    }
    REQUIRE(found);
}

TEST_CASE("Graph: non-overlapping routes not flagged", "[graph]") {
    GraphResult r(
        "ROLE admin\n"
        "ALLOW GET /users ROLE admin\n"
        "ALLOW GET /posts ROLE admin\n"
    );
    REQUIRE(r.ok());
    auto overlaps = r.graph.detect_overlapping_routes();
    REQUIRE(overlaps.empty());
}

// ---------------------------------------------------------------------------
// 6. can_access
// ---------------------------------------------------------------------------

TEST_CASE("Graph: can_access direct permission", "[graph]") {
    GraphResult r(
        "ROLE admin\n"
        "ALLOW GET /admin/dashboard ROLE admin\n"
    );
    REQUIRE(r.ok());
    REQUIRE(r.graph.can_access("admin", "/admin/dashboard", HttpMethod::GET));
}

TEST_CASE("Graph: can_access inherited permission", "[graph]") {
    GraphResult r(
        "ROLE base\n"
        "ROLE derived EXTENDS base\n"
        "ALLOW GET /data ROLE base\n"
    );
    REQUIRE(r.ok());
    // derived inherits from base, so it should be able to access /data
    REQUIRE(r.graph.can_access("derived", "/data", HttpMethod::GET));
}

// ---------------------------------------------------------------------------
// 7. Impact analysis
// ---------------------------------------------------------------------------

TEST_CASE("Graph: impact_of_role includes direct endpoints", "[graph]") {
    GraphResult r(
        "ROLE admin\n"
        "ALLOW GET /users ROLE admin\n"
        "ALLOW POST /reports ROLE admin\n"
    );
    REQUIRE(r.ok());
    auto impact = r.graph.impact_of_role("admin");
    REQUIRE(impact.endpoints.size() >= 2);
}

TEST_CASE("Graph: impact_of_role includes resources via ownership", "[graph]") {
    GraphResult r(
        "ROLE user\n"
        "RESOURCE Order { id: string }\n"
        "OWNER user CAN read ON Order\n"
    );
    REQUIRE(r.ok());
    auto impact = r.graph.impact_of_role("user");
    REQUIRE(std::find(impact.resources.begin(), impact.resources.end(), "Order")
            != impact.resources.end());
}

// ---------------------------------------------------------------------------
// 8. JSON export
// ---------------------------------------------------------------------------

TEST_CASE("Graph: JSON export contains nodes and edges", "[graph]") {
    GraphResult r(
        "ROLE admin\n"
        "ALLOW GET /x ROLE admin\n"
    );
    REQUIRE(r.ok());
    std::string j = r.graph.to_json();
    REQUIRE(j.find("\"nodes\"") != std::string::npos);
    REQUIRE(j.find("\"edges\"") != std::string::npos);
    REQUIRE(j.find("\"admin\"") != std::string::npos);
    REQUIRE(j.find("\"/x\"")    != std::string::npos);
    REQUIRE(j.find("\"Allows\"")!= std::string::npos);
}

TEST_CASE("Graph: JSON export includes node kind and edge kind", "[graph]") {
    GraphResult r(
        "ROLE user EXTENDS base\n"
        "ROLE base\n"
    );
    REQUIRE(r.ok());
    std::string j = r.graph.to_json();
    REQUIRE(j.find("\"Role\"")    != std::string::npos);
    REQUIRE(j.find("\"Inherits\"")!= std::string::npos);
}
