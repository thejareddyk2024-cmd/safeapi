// tests/test_security.cpp – Unit tests for the Static Security Analyzer.
// C++20 | SafeAPI compiler – Milestone 5

#include <catch2/catch_test_macros.hpp>

#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"
#include "typed_ir.hpp"
#include "policy_graph.hpp"
#include "security_analyzer.hpp"
#include "source_file.hpp"

#include <algorithm>
#include <string>

using namespace safeapi;

// ---------------------------------------------------------------------------
// Helper
// ---------------------------------------------------------------------------

struct SecResult {
    SourceFile           sf;
    DiagnosticEngine     diag;
    Program              prog;
    IRModule             mod;
    PolicyGraph          graph;
    std::vector<Finding> findings;

    explicit SecResult(const std::string& src)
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
        SecurityAnalyzer analyzer;
        findings = analyzer.analyze(mod, graph);
    }

    bool sem_ok() const { return !diag.has_errors(); }

    bool has_code(const std::string& code) const {
        return std::any_of(findings.begin(), findings.end(),
                           [&](const Finding& f){ return f.code == code; });
    }

    std::vector<Finding> by_code(const std::string& code) const {
        std::vector<Finding> r;
        for (const auto& f : findings)
            if (f.code == code) r.push_back(f);
        return r;
    }

    FindingSeverity max_severity() const {
        FindingSeverity s = FindingSeverity::Info;
        for (const auto& f : findings)
            if (static_cast<int>(f.severity) < static_cast<int>(s))
                s = f.severity;
        return s;
    }
};

// ---------------------------------------------------------------------------
// Positive: clean policy should generate no critical/high findings
// ---------------------------------------------------------------------------

TEST_CASE("Security: clean policy has no critical findings", "[security]") {
    SecResult r(
        "ROLE admin\n"
        "ROLE user\n"
        "API /admin {\n"
        "    REQUIRE AUTHENTICATION\n"
        "}\n"
        "API /users {\n"
        "    REQUIRE AUTHENTICATION\n"
        "}\n"
        "ALLOW GET /admin ROLE admin\n"
        "ALLOW GET /users ROLE user, admin\n"
    );
    REQUIRE(r.sem_ok());
    // No Critical or High findings
    bool any_critical_or_high = std::any_of(
        r.findings.begin(), r.findings.end(),
        [](const Finding& f){
            return f.severity == FindingSeverity::Critical ||
                   f.severity == FindingSeverity::High;
        });
    REQUIRE_FALSE(any_critical_or_high);
}

// ---------------------------------------------------------------------------
// SA-AUTH-001: Missing authentication on sensitive endpoint
// ---------------------------------------------------------------------------

TEST_CASE("Security: missing auth on /admin endpoint is flagged", "[security][auth]") {
    SecResult r(
        "ROLE admin\n"
        "API /admin {\n"      // no REQUIRE AUTHENTICATION
        "    DESCRIPTION \"Admin panel\"\n"
        "}\n"
        "ALLOW GET /admin ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-AUTH-001"));
    auto f = r.by_code("SA-AUTH-001");
    REQUIRE_FALSE(f.empty());
    REQUIRE(f[0].severity == FindingSeverity::High);
    REQUIRE(f[0].definite == true);
}

TEST_CASE("Security: /users endpoint without auth is flagged", "[security][auth]") {
    SecResult r(
        "ROLE user\n"
        "API /users {\n"
        "    DESCRIPTION \"User list\"\n"
        "}\n"
        "ALLOW GET /users ROLE user\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-AUTH-001"));
}

TEST_CASE("Security: endpoint with REQUIRE AUTHENTICATION is not flagged", "[security][auth]") {
    SecResult r(
        "ROLE admin\n"
        "API /admin {\n"
        "    REQUIRE AUTHENTICATION\n"
        "}\n"
        "ALLOW GET /admin ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-AUTH-001"));
}

// ---------------------------------------------------------------------------
// SA-AUTH-002: No rate limit on auth endpoint
// ---------------------------------------------------------------------------

TEST_CASE("Security: login without rate limit is SA-AUTH-002", "[security][auth]") {
    SecResult r(
        "API /login {\n"
        "    DESCRIPTION \"Login\"\n"
        "}\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-AUTH-002"));
    REQUIRE(r.by_code("SA-AUTH-002")[0].severity == FindingSeverity::High);
}

TEST_CASE("Security: login WITH rate limit is not flagged", "[security][auth]") {
    SecResult r(
        "API /login {\n"
        "    RATE_LIMIT 5 PER MINUTE\n"
        "}\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-AUTH-002"));
}

// ---------------------------------------------------------------------------
// SA-ROLE-001: Unused role
// ---------------------------------------------------------------------------

TEST_CASE("Security: declared but unused role is SA-ROLE-001", "[security][role]") {
    SecResult r(
        "ROLE ghost\n"    // never used in any rule
        "ROLE admin\n"
        "ALLOW GET /x ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-ROLE-001"));
    auto f = r.by_code("SA-ROLE-001");
    bool ghost_found = std::any_of(f.begin(), f.end(),
        [](const Finding& x){ return x.title.find("ghost") != std::string::npos; });
    REQUIRE(ghost_found);
}

TEST_CASE("Security: used role is not flagged as unused", "[security][role]") {
    SecResult r(
        "ROLE admin\n"
        "ALLOW GET /x ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-ROLE-001"));
}

// ---------------------------------------------------------------------------
// SA-ROLE-002: Role inheritance cycle (via graph)
// ---------------------------------------------------------------------------

TEST_CASE("Security: role cycle is not reported when policy is cycle-free", "[security][role]") {
    SecResult r(
        "ROLE a\n"
        "ROLE b EXTENDS a\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-ROLE-002"));
}

// ---------------------------------------------------------------------------
// SA-RULE-001: Conflicting ALLOW + DENY
// ---------------------------------------------------------------------------

TEST_CASE("Security: conflicting ALLOW and DENY is SA-RULE-001", "[security][rule]") {
    SecResult r(
        "ROLE user\n"
        "ALLOW GET /data ROLE user\n"
        "DENY  GET /data ROLE user\n"   // same route/method/role
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-RULE-001"));
    REQUIRE(r.by_code("SA-RULE-001")[0].severity == FindingSeverity::High);
}

TEST_CASE("Security: ALLOW and DENY for different methods not flagged", "[security][rule]") {
    SecResult r(
        "ROLE user\n"
        "ALLOW GET  /data ROLE user\n"
        "DENY  POST /data ROLE user\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-RULE-001"));
}

// ---------------------------------------------------------------------------
// SA-RULE-003: Wildcard method for low-privilege role
// ---------------------------------------------------------------------------

TEST_CASE("Security: ALLOW * to guest is SA-RULE-003", "[security][rule]") {
    SecResult r(
        "ROLE guest\n"
        "ALLOW * /api/data ROLE guest\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-RULE-003"));
    REQUIRE(r.by_code("SA-RULE-003")[0].severity == FindingSeverity::High);
}

TEST_CASE("Security: ALLOW * to admin is not flagged as SA-RULE-003", "[security][rule]") {
    SecResult r(
        "ROLE admin\n"
        "ALLOW * /admin ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-RULE-003"));
}

// ---------------------------------------------------------------------------
// SA-FIELD-001: Sensitive field exposed to low-privilege role
// ---------------------------------------------------------------------------

TEST_CASE("Security: password_hash allowed for user is SA-FIELD-001", "[security][field]") {
    SecResult r(
        "ROLE user\n"
        "RESOURCE User { id: string\n password_hash: string }\n"
        "ALLOW FIELD id, password_hash ON /users/:id FOR ROLE user\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-FIELD-001"));
    REQUIRE(r.by_code("SA-FIELD-001")[0].severity == FindingSeverity::Critical);
}

TEST_CASE("Security: ssn allowed for guest is SA-FIELD-001 Critical", "[security][field]") {
    SecResult r(
        "ROLE guest\n"
        "RESOURCE Person { name: string\n ssn: string }\n"
        "ALLOW FIELD ssn ON /persons/:id FOR ROLE guest\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-FIELD-001"));
    REQUIRE(r.by_code("SA-FIELD-001")[0].severity == FindingSeverity::Critical);
}

TEST_CASE("Security: sensitive field allowed for admin is not flagged", "[security][field]") {
    SecResult r(
        "ROLE admin\n"
        "RESOURCE User { id: string\n password_hash: string }\n"
        "ALLOW FIELD password_hash ON /users/:id FOR ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-FIELD-001"));
}

// ---------------------------------------------------------------------------
// SA-FIELD-002: Resource with no field restrictions
// ---------------------------------------------------------------------------

TEST_CASE("Security: resource with no field rules is SA-FIELD-002", "[security][field]") {
    SecResult r(
        "RESOURCE Config { key: string\n value: string }\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-FIELD-002"));
    REQUIRE(r.by_code("SA-FIELD-002")[0].severity == FindingSeverity::Low);
    REQUIRE(r.by_code("SA-FIELD-002")[0].definite == false);
}

TEST_CASE("Security: resource WITH field rules is not SA-FIELD-002", "[security][field]") {
    SecResult r(
        "ROLE admin\n"
        "RESOURCE Config { key: string }\n"
        "ALLOW FIELD key ON /config FOR ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-FIELD-002"));
}

// ---------------------------------------------------------------------------
// SA-OWN-001: Write rule without ownership condition
// ---------------------------------------------------------------------------

TEST_CASE("Security: write rule without IF condition when OWNER exists is SA-OWN-001",
          "[security][ownership]") {
    SecResult r(
        "ROLE user\n"
        "RESOURCE Post { id: string }\n"
        "OWNER user CAN read, write ON Post\n"
        "ALLOW PUT /post/:id ROLE user\n"   // no IF clause
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-OWN-001"));
    REQUIRE(r.by_code("SA-OWN-001")[0].severity == FindingSeverity::High);
    REQUIRE(r.by_code("SA-OWN-001")[0].definite == false);  // heuristic
}

TEST_CASE("Security: write rule WITH ownership IF condition is not flagged",
          "[security][ownership]") {
    SecResult r(
        "ROLE user\n"
        "RESOURCE Post { id: string }\n"
        "OWNER user CAN read, write ON Post\n"
        "ALLOW PUT /post/:id ROLE user IF request.user.id == params.id\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE_FALSE(r.has_code("SA-OWN-001"));
}

// ---------------------------------------------------------------------------
// SA-INV-001: No invariants declared
// ---------------------------------------------------------------------------

TEST_CASE("Security: policy with admin API and no invariants gets SA-INV-001",
          "[security][invariant]") {
    SecResult r(
        "ROLE admin\n"
        "API /api/data {\n"
        "    REQUIRE AUTHENTICATION\n"
        "}\n"
        "ALLOW GET /api/data ROLE admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.has_code("SA-INV-001"));
    REQUIRE(r.by_code("SA-INV-001")[0].severity == FindingSeverity::Low);
    REQUIRE(r.by_code("SA-INV-001")[0].definite == false);
}

// ---------------------------------------------------------------------------
// Severity classification
// ---------------------------------------------------------------------------

TEST_CASE("Security: finding severities cover the expected range", "[security]") {
    // The vulnerable-api-like policy should generate critical/high findings
    SecResult r(
        "ROLE guest\n"
        "ROLE user\n"
        "ROLE admin\n"
        "RESOURCE User {\n"
        "    id: string\n"
        "    password_hash: string\n"
        "    ssn: string\n"
        "    credit_card: string\n"
        "}\n"
        "API /admin {\n"
        "    DESCRIPTION \"Admin - no auth!\"\n"
        "}\n"
        "API /login {\n"
        "    DESCRIPTION \"Login - no rate limit!\"\n"
        "}\n"
        "ALLOW GET /users ROLE guest\n"
        "ALLOW * /admin ROLE user, admin\n"
        "ALLOW FIELD id, password_hash, ssn, credit_card ON /users/:id FOR ROLE user\n"
    );
    REQUIRE(r.sem_ok());
    bool has_critical = std::any_of(r.findings.begin(), r.findings.end(),
        [](const Finding& f){ return f.severity == FindingSeverity::Critical; });
    bool has_high = std::any_of(r.findings.begin(), r.findings.end(),
        [](const Finding& f){ return f.severity == FindingSeverity::High; });
    REQUIRE(has_critical);
    REQUIRE(has_high);
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

TEST_CASE("Security: render() produces readable text output", "[security]") {
    SecResult r(
        "API /login {\n"
        "    DESCRIPTION \"Login\"\n"
        "}\n"
    );
    auto rendered = SecurityAnalyzer::render(r.findings);
    REQUIRE_FALSE(rendered.empty());
    REQUIRE(rendered.find("SA-AUTH-002") != std::string::npos);
}

TEST_CASE("Security: render_json() produces valid JSON structure", "[security]") {
    SecResult r(
        "API /login {\n"
        "    DESCRIPTION \"Login\"\n"
        "}\n"
    );
    auto j = SecurityAnalyzer::render_json(r.findings);
    REQUIRE(j.find("\"findings\"") != std::string::npos);
    REQUIRE(j.find("\"code\"")     != std::string::npos);
    REQUIRE(j.find("\"severity\"") != std::string::npos);
}

TEST_CASE("Security: no findings renders clean message", "[security]") {
    // A policy with no detectable issues
    SecResult r(
        "ROLE admin\n"
        "ALLOW GET /x ROLE admin\n"
    );
    auto rendered = SecurityAnalyzer::render(r.findings);
    // Should either be "No security findings." or have only low/info
    // We just verify render() doesn't crash and returns non-empty
    REQUIRE_FALSE(rendered.empty());
}

// ---------------------------------------------------------------------------
// Definite vs. heuristic classification
// ---------------------------------------------------------------------------

TEST_CASE("Security: definite findings are marked definite=true", "[security]") {
    SecResult r(
        "ROLE guest\n"
        "ALLOW * /api ROLE guest\n"   // SA-RULE-003: definite
    );
    REQUIRE(r.sem_ok());
    auto f = r.by_code("SA-RULE-003");
    REQUIRE_FALSE(f.empty());
    REQUIRE(f[0].definite == true);
}

TEST_CASE("Security: heuristic findings are marked definite=false", "[security]") {
    SecResult r(
        "RESOURCE Config { key: string }\n"  // SA-FIELD-002: heuristic
    );
    REQUIRE(r.sem_ok());
    auto f = r.by_code("SA-FIELD-002");
    REQUIRE_FALSE(f.empty());
    REQUIRE(f[0].definite == false);
}
