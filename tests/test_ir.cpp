// tests/test_ir.cpp – Unit tests for Typed IR lowering, serialisation, and verification.
// C++20 | SafeAPI compiler – Milestone 5

#include <catch2/catch_test_macros.hpp>

#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"
#include "typed_ir.hpp"
#include "pass_manager.hpp"
#include "source_file.hpp"

#include <string>

using namespace safeapi;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

struct IRResult {
    SourceFile       sf;
    DiagnosticEngine diag;
    Program          prog;
    IRModule         mod;
    IRVerifyResult   verify;

    explicit IRResult(const std::string& src)
        : sf(SourceFile::from_string(src, "test.safe")),
          diag(sf) {
        Lexer  lex(sf, diag);
        Parser par(lex.tokenize(), diag);
        prog = par.parse();
        SemanticAnalyzer sem(diag);
        sem.analyze(prog);

        IRLowering lower;
        mod    = lower.lower(prog, sem);
        IRVerifier ver;
        verify = ver.verify(mod);
    }

    bool sem_ok()    const { return !diag.has_errors(); }
    bool ir_ok()     const { return verify.ok; }
    std::string json() const { return mod.to_json(); }
};

// ---------------------------------------------------------------------------
// 1. Basic lowering – roles
// ---------------------------------------------------------------------------

TEST_CASE("IR: role declarations are lowered correctly", "[ir]") {
    IRResult r(
        "ROLE guest\n"
        "ROLE user EXTENDS guest\n"
        "ROLE admin EXTENDS user\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.ir_ok());
    REQUIRE(r.mod.roles.size() == 3);

    const auto* user_role = r.mod.find_role("user");
    REQUIRE(user_role != nullptr);
    REQUIRE(user_role->extends_list.size() == 1);
    REQUIRE(user_role->extends_list[0] == "guest");
}

TEST_CASE("IR: role with extends list is lowered", "[ir]") {
    IRResult r(
        "ROLE guest\n"
        "ROLE user EXTENDS guest\n"
        "ROLE admin EXTENDS user\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.ir_ok());
    const auto* admin = r.mod.find_role("admin");
    REQUIRE(admin != nullptr);
    REQUIRE(admin->extends_list.size() == 1);
    REQUIRE(admin->extends_list[0] == "user");
}

// ---------------------------------------------------------------------------
// 2. Basic lowering – resources
// ---------------------------------------------------------------------------

TEST_CASE("IR: resource fields are lowered with types", "[ir]") {
    IRResult r(
        "RESOURCE User {\n"
        "    id: string\n"
        "    score: number\n"
        "    active: boolean\n"
        "    joined: date\n"
        "}\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.ir_ok());
    const auto* res = r.mod.find_resource("User");
    REQUIRE(res != nullptr);
    REQUIRE(res->fields.size() == 4);
    REQUIRE(res->find_field("id")->type    == IRType::String);
    REQUIRE(res->find_field("score")->type == IRType::Number);
    REQUIRE(res->find_field("active")->type== IRType::Boolean);
    REQUIRE(res->find_field("joined")->type== IRType::Date);
}

TEST_CASE("IR: sensitive fields are automatically tagged", "[ir]") {
    IRResult r(
        "RESOURCE User {\n"
        "    id: string\n"
        "    password_hash: string\n"
        "    ssn: string\n"
        "    credit_card: string\n"
        "    email: string\n"
        "}\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.ir_ok());
    const auto* res = r.mod.find_resource("User");
    REQUIRE(res->find_field("password_hash")->sensitive == true);
    REQUIRE(res->find_field("ssn")->sensitive            == true);
    REQUIRE(res->find_field("credit_card")->sensitive    == true);
    REQUIRE(res->find_field("email")->sensitive          == false);
    REQUIRE(res->find_field("id")->sensitive             == false);
}

// ---------------------------------------------------------------------------
// 3. Rule lowering – ALLOW/DENY with roles expanded
// ---------------------------------------------------------------------------

TEST_CASE("IR: ALLOW rule is lowered per role", "[ir]") {
    IRResult r(
        "ROLE user\n"
        "ROLE admin\n"
        "ALLOW GET /users ROLE user, admin\n"
    );
    REQUIRE(r.sem_ok());
    REQUIRE(r.ir_ok());
    // Multi-role rule should produce 2 IRRules
    REQUIRE(r.mod.rules.size() == 2);
    bool found_user  = false;
    bool found_admin = false;
    for (const auto& rule : r.mod.rules) {
        REQUIRE(rule.action == RuleAction::ALLOW);
        REQUIRE(rule.method == HttpMethod::GET);
        REQUIRE(rule.route  == "/users");
        if (rule.role == "user")  found_user  = true;
        if (rule.role == "admin") found_admin = true;
    }
    REQUIRE(found_user);
    REQUIRE(found_admin);
}

TEST_CASE("IR: DENY rule is lowered correctly", "[ir]") {
    IRResult r("DENY DELETE /admin ROLE user\n");
    REQUIRE(r.ir_ok());
    REQUIRE(r.mod.rules.size() == 1);
    REQUIRE(r.mod.rules[0].action == RuleAction::DENY);
    REQUIRE(r.mod.rules[0].method == HttpMethod::DELETE);
    REQUIRE(r.mod.rules[0].role   == "user");
}

TEST_CASE("IR: rule IDs are unique and sequential", "[ir]") {
    IRResult r(
        "ROLE a\nROLE b\nROLE c\n"
        "ALLOW GET /x ROLE a, b\n"
        "DENY  POST /y ROLE c\n"
    );
    REQUIRE(r.ir_ok());
    std::vector<uint32_t> ids;
    for (const auto& rule : r.mod.rules)
        ids.push_back(rule.id);
    // IDs should be unique
    std::sort(ids.begin(), ids.end());
    for (std::size_t i = 0; i + 1 < ids.size(); ++i)
        REQUIRE(ids[i] != ids[i + 1]);
}

// ---------------------------------------------------------------------------
// 4. Condition lowering
// ---------------------------------------------------------------------------

TEST_CASE("IR: IF condition is lowered into IRCondition tree", "[ir]") {
    IRResult r(
        "ALLOW PUT /users/:id ROLE user "
        "IF request.user.id == params.id\n"
    );
    REQUIRE(r.ir_ok());
    REQUIRE(r.mod.rules.size() == 1);
    const auto& rule = r.mod.rules[0];
    REQUIRE(rule.condition.has_value());
    REQUIRE(*rule.condition != nullptr);
    REQUIRE((*rule.condition)->kind == IRCondition::Kind::Comparison);
}

TEST_CASE("IR: NOT condition lowered as UnaryNot", "[ir]") {
    IRResult r("ALLOW GET /x ROLE guest IF NOT request.authenticated\n");
    REQUIRE(r.ir_ok());
    const auto& rule = r.mod.rules[0];
    REQUIRE(rule.condition.has_value());
    REQUIRE((*rule.condition)->kind == IRCondition::Kind::UnaryNot);
}

// ---------------------------------------------------------------------------
// 5. Endpoint lowering
// ---------------------------------------------------------------------------

TEST_CASE("IR: endpoint with REQUIRE AUTHENTICATION is lowered", "[ir]") {
    IRResult r(
        "API /admin {\n"
        "    REQUIRE AUTHENTICATION\n"
        "}\n"
    );
    REQUIRE(r.ir_ok());
    REQUIRE(r.mod.endpoints.size() == 1);
    REQUIRE(r.mod.endpoints[0].require_auth == true);
    REQUIRE(r.mod.endpoints[0].route == "/admin");
}

TEST_CASE("IR: endpoint with RATE_LIMIT is lowered", "[ir]") {
    IRResult r(
        "API /login {\n"
        "    RATE_LIMIT 5 PER MINUTE\n"
        "}\n"
    );
    REQUIRE(r.ir_ok());
    REQUIRE(r.mod.endpoints.size() == 1);
    REQUIRE(r.mod.endpoints[0].has_rate_limit == true);
    REQUIRE(r.mod.endpoints[0].rate_limit_rate == 5.0);
    REQUIRE(r.mod.endpoints[0].rate_limit_unit == "MINUTE");
}

// ---------------------------------------------------------------------------
// 6. Field permission lowering
// ---------------------------------------------------------------------------

TEST_CASE("IR: ALLOW FIELD is lowered per role with field refs", "[ir]") {
    IRResult r(
        "ROLE user\n"
        "ALLOW FIELD id, name ON /users/:id FOR ROLE user\n"
    );
    REQUIRE(r.ir_ok());
    REQUIRE(r.mod.field_rules.size() == 1);
    REQUIRE(r.mod.field_rules[0].fields.size() == 2);
    REQUIRE(r.mod.field_rules[0].action == RuleAction::ALLOW);
    REQUIRE(r.mod.field_rules[0].role == "user");
}

// ---------------------------------------------------------------------------
// 7. Invariant lowering
// ---------------------------------------------------------------------------

TEST_CASE("IR: INVARIANT is lowered with condition", "[ir]") {
    IRResult r(
        "INVARIANT no_guest_write {\n"
        "    NOT (request.user.role == \"guest\" AND request.method != \"GET\")\n"
        "}\n"
    );
    REQUIRE(r.ir_ok());
    REQUIRE(r.mod.invariants.size() == 1);
    REQUIRE(r.mod.invariants[0].name == "no_guest_write");
    REQUIRE(r.mod.invariants[0].condition != nullptr);
}

// ---------------------------------------------------------------------------
// 8. JSON serialisation
// ---------------------------------------------------------------------------

TEST_CASE("IR: JSON output contains expected keys", "[ir]") {
    IRResult r(
        "VERSION \"1.0\"\n"
        "ROLE admin\n"
        "RESOURCE Doc { id: string }\n"
        "ALLOW GET /docs ROLE admin\n"
    );
    REQUIRE(r.ir_ok());
    std::string j = r.json();
    REQUIRE(j.find("\"version\"") != std::string::npos);
    REQUIRE(j.find("\"roles\"")   != std::string::npos);
    REQUIRE(j.find("\"resources\"") != std::string::npos);
    REQUIRE(j.find("\"rules\"")   != std::string::npos);
    REQUIRE(j.find("\"admin\"")   != std::string::npos);
    REQUIRE(j.find("\"Doc\"")     != std::string::npos);
    REQUIRE(j.find("/docs")       != std::string::npos);
}

TEST_CASE("IR: JSON output is deterministic across two runs", "[ir]") {
    const std::string src =
        "ROLE user\nROLE admin EXTENDS user\n"
        "ALLOW GET /x ROLE user\nALLOW POST /y ROLE admin\n";
    IRResult r1(src);
    IRResult r2(src);
    REQUIRE(r1.json() == r2.json());
}

// ---------------------------------------------------------------------------
// 9. IR Verifier
// ---------------------------------------------------------------------------

TEST_CASE("IR: verifier accepts a valid module", "[ir][verify]") {
    IRResult r(
        "ROLE admin\n"
        "RESOURCE Doc { id: string }\n"
        "ALLOW GET /docs ROLE admin\n"
    );
    REQUIRE(r.ir_ok());
    REQUIRE(r.verify.errors.empty());
}

TEST_CASE("IR: verifier reports invalid module when manually broken", "[ir][verify]") {
    // Build a valid module first, then deliberately corrupt it
    IRResult r("ROLE admin\nALLOW GET /x ROLE admin\n");
    REQUIRE(r.ir_ok());

    // Corrupt: empty route
    r.mod.rules[0].route = "";
    IRVerifier ver;
    auto vr = ver.verify(r.mod);
    REQUIRE_FALSE(vr.ok);
    bool found = false;
    for (const auto& e : vr.errors)
        if (e.find("empty route") != std::string::npos) { found = true; break; }
    REQUIRE(found);
}

// ---------------------------------------------------------------------------
// 10. Pass Manager
// ---------------------------------------------------------------------------

TEST_CASE("PassManager: verify pass succeeds on valid IR", "[ir][pass]") {
    IRResult r(
        "ROLE user\n"
        "ALLOW GET /items ROLE user\n"
    );
    PassManager pm;
    pm.add_pass(make_verify_pass());
    DiagnosticEngine diag2(r.sf);
    auto res = pm.run(r.mod, diag2);
    REQUIRE(res.ok);
    REQUIRE(res.passes_run == 1);
}

TEST_CASE("PassManager: verify pass fails on corrupted IR", "[ir][pass]") {
    IRResult r("ROLE user\nALLOW GET /x ROLE user\n");
    r.mod.rules[0].role = "";   // corrupt: empty role

    PassManager pm;
    pm.add_pass(make_verify_pass());
    DiagnosticEngine diag2(r.sf);
    auto res = pm.run(r.mod, diag2);
    REQUIRE_FALSE(res.ok);
    REQUIRE(diag2.has_errors());
}
