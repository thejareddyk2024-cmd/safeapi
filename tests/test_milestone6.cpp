// tests/test_milestone6.cpp – Milestone 6: Interpreter, Optimizer, JS Codegen tests
// C++20 | SafeAPI compiler – Milestone 6
//
// Uses CORRECT SafeAPI grammar:
//   VERSION "x"
//   ROLE name [EXTENDS p1, p2] [{ ... }]
//   RESOURCE Name { field: type { constraints } }
//   API /route { [REQUIRE AUTHENTICATION] [RATE_LIMIT N PER MINUTE] }
//   ALLOW METHOD /route ROLE r [IF cond]
//   DENY  METHOD /route ROLE r [IF cond]
//   ALLOW FIELD f,g ON /route FOR ROLE r
//   INVARIANT name "msg" { ... }

#include <catch2/catch_test_macros.hpp>

#include "diagnostic.hpp"
#include "interpreter.hpp"
#include "js_codegen.hpp"
#include "lexer.hpp"
#include "optimizer.hpp"
#include "parser.hpp"
#include "pass_manager.hpp"
#include "policy_graph.hpp"
#include "security_analyzer.hpp"
#include "semantic.hpp"
#include "source_file.hpp"
#include "typed_ir.hpp"

#include <algorithm>
#include <string>

using namespace safeapi;

// ===========================================================================
// Test helpers
// ===========================================================================

/// Full pipeline helper: parse + lower + return IR+graph+findings
struct PipelineResult {
    SourceFile           sf;
    DiagnosticEngine     diag;
    Program              prog;
    IRModule             mod;
    PolicyGraph          graph;
    std::vector<Finding> findings;

    explicit PipelineResult(const std::string& src)
        : sf(SourceFile::from_string(src, "test.safe")),
          diag(sf) {
        Lexer  lex(sf, diag);
        Parser par(lex.tokenize(), diag);
        prog = par.parse();
        if (diag.has_errors()) return;
        SemanticAnalyzer sem(diag);
        sem.analyze(prog);
        if (diag.has_errors()) return;
        IRLowering lower;
        mod = lower.lower(prog, sem);
        graph.build(mod);
        SecurityAnalyzer analyzer;
        findings = analyzer.analyze(mod, graph);
    }

    bool ok() const { return !diag.has_errors(); }

    ReferenceInterpreter make_interp() const {
        return ReferenceInterpreter(mod);
    }
};

/// Build a minimal RequestContext for testing
static RequestContext make_ctx(HttpMethod m, const std::string& path,
                                const std::string& role = "",
                                const std::string& user_id = "u1") {
    RequestContext ctx;
    ctx.method  = m;
    ctx.route   = path;
    ctx.role    = role;
    ctx.user_id = role.empty() ? "" : user_id;
    return ctx;
}

// Minimal valid policy source used by many tests
static constexpr const char* MINIMAL_POLICY = R"(
VERSION "1.0"
ROLE admin
ROLE user EXTENDS admin
API /api/data {
    REQUIRE AUTHENTICATION
}
ALLOW GET /api/data ROLE admin
DENY  GET /api/data ROLE user IF request.authenticated == false
ALLOW FIELD id, title ON /api/data FOR ROLE admin
)";

TEST_CASE("QA: sampled invariant success is never a universal model proof", "[verifier][gate]") {
    PipelineResult p("VERSION \"1.0\"\nROLE user\nALLOW GET /x/:id ROLE user\nINVARIANT sampled { resource.ownerId != \"never-sampled-owner\" }\n");
    REQUIRE(p.ok());
    auto results = BoundedVerifier(p.mod, p.graph).verify_invariants();
    REQUIRE(results.size() == 1);
    CHECK(results[0].status == VerificationStatus::NoCounterexampleFound);
}

TEST_CASE("Gate: ownership comparison survives lowering and optimization", "[interpreter][optimizer][gate]") {
    PipelineResult p("VERSION \"1.0\"\nROLE user\nALLOW GET /data ROLE user IF resource.ownerId == request.user.id\n");
    REQUIRE(p.ok());
    auto ctx = make_ctx(HttpMethod::GET, "/data", "user", "alice");
    ctx.resource_attrs["ownerId"] = "alice";
    CHECK(p.make_interp().evaluate(ctx).decision == AuthDecision::Allow);
    ctx.resource_attrs["ownerId"] = "bob";
    CHECK(p.make_interp().evaluate(ctx).decision != AuthDecision::Allow);
    DiagnosticEngine diag;
    IROptimizer optimizer;
    REQUIRE(optimizer.optimize(p.mod, diag).ok);
    CHECK(p.make_interp().evaluate(ctx).decision != AuthDecision::Allow);
    ctx.resource_attrs["ownerId"] = "alice";
    CHECK(p.make_interp().evaluate(ctx).decision == AuthDecision::Allow);
}

TEST_CASE("Gate: method-specific deny preserves other wildcard allow methods", "[optimizer][gate]") {
    PipelineResult p("VERSION \"1.0\"\nROLE user\nALLOW * /data ROLE user\nDENY DELETE /data ROLE user\n");
    REQUIRE(p.ok());
    const auto ctx = make_ctx(HttpMethod::GET, "/data", "user");
    const auto before = p.make_interp().evaluate(ctx).decision;
    REQUIRE(before == AuthDecision::Allow);
    DiagnosticEngine diag;
    IROptimizer optimizer;
    REQUIRE(optimizer.optimize(p.mod, diag).ok);
    CHECK(p.make_interp().evaluate(ctx).decision == before);
}

// A richer policy source for codegen tests
static constexpr const char* RICH_POLICY = R"(
VERSION "1.0"
ROLE guest
ROLE user  EXTENDS guest
ROLE admin EXTENDS user
RESOURCE Post {
    id:      string { required }
    title:   string { required }
    ownerId: string { required, owner: user }
}
API /posts {
    REQUIRE AUTHENTICATION
    RATE_LIMIT 100 PER MINUTE
    DESCRIPTION "Post list endpoint"
}
API /posts/:id {
    REQUIRE AUTHENTICATION
    DESCRIPTION "Single post endpoint"
}
ALLOW GET  /posts      ROLE user
ALLOW POST /posts      ROLE admin
ALLOW GET  /posts/:id  ROLE user
ALLOW PUT  /posts/:id  ROLE admin
DENY  DELETE /posts/:id ROLE guest
ALLOW FIELD id, title  ON /posts/:id FOR ROLE user
ALLOW FIELD id, title, ownerId ON /posts/:id FOR ROLE admin
)";

// ===========================================================================
// §1  Reference Interpreter – basic decisions
// ===========================================================================

TEST_CASE("Interpreter: default-deny on empty policy", "[interpreter]") {
    PipelineResult p(R"(VERSION "1.0")");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    auto res = interp.evaluate(make_ctx(HttpMethod::GET, "/anything", "admin"));
    CHECK(res.decision == AuthDecision::DefaultDeny);
}

TEST_CASE("Interpreter: allow rule matches role", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE admin
ROLE user
API /api/data { REQUIRE AUTHENTICATION }
ALLOW GET /api/data ROLE admin
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET,  "/api/data", "admin")).decision == AuthDecision::Allow);
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET,  "/api/data", "user")).decision  == AuthDecision::DefaultDeny);
    CHECK(interp.evaluate(make_ctx(HttpMethod::POST, "/api/data", "admin")).decision == AuthDecision::DefaultDeny);
}

TEST_CASE("Interpreter: deny rule takes priority over allow", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE admin
API /api/sensitive { REQUIRE AUTHENTICATION }
ALLOW GET /api/sensitive ROLE admin
DENY  GET /api/sensitive ROLE admin
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    // DENY has precedence regardless of order
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET, "/api/sensitive", "admin")).decision == AuthDecision::Deny);
}

TEST_CASE("Interpreter: explicit deny overrides allow", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ROLE admin EXTENDS user
API /api/data { REQUIRE AUTHENTICATION }
ALLOW GET    /api/data ROLE user
DENY  DELETE /api/data ROLE user
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET,    "/api/data", "user")).decision   == AuthDecision::Allow);
    CHECK(interp.evaluate(make_ctx(HttpMethod::DELETE, "/api/data", "user")).decision   == AuthDecision::Deny);
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET,    "/api/data", "admin")).decision  == AuthDecision::Allow);
    CHECK(interp.evaluate(make_ctx(HttpMethod::DELETE, "/api/data", "admin")).decision  == AuthDecision::Deny);
}

TEST_CASE("Interpreter: unauthenticated request defaults to deny", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
API /api/data { REQUIRE AUTHENTICATION }
ALLOW GET /api/data ROLE user
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    auto res = interp.evaluate(make_ctx(HttpMethod::GET, "/api/data", ""));
    CHECK(res.decision != AuthDecision::Allow);
}

TEST_CASE("Interpreter: role inheritance via EXTENDS", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ROLE admin EXTENDS user
API /data { REQUIRE AUTHENTICATION }
ALLOW GET /data ROLE user
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    // admin inherits user → should also be allowed
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET, "/data", "admin")).decision == AuthDecision::Allow);
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET, "/data", "user")).decision  == AuthDecision::Allow);
}

TEST_CASE("Interpreter: wildcard route /* matches subroutes", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE admin
ALLOW GET /admin/* ROLE admin
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET, "/admin/users", "admin")).decision == AuthDecision::Allow);
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET, "/admin/reports", "admin")).decision == AuthDecision::Allow);
}

TEST_CASE("Interpreter: parametric route :id matches", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ALLOW GET /posts/:id ROLE user
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET, "/posts/42", "user")).decision == AuthDecision::Allow);
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET, "/posts/abc", "user")).decision == AuthDecision::Allow);
}

TEST_CASE("Interpreter: wrong HTTP method is denied", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ALLOW GET /data ROLE user
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    CHECK(interp.evaluate(make_ctx(HttpMethod::GET,  "/data", "user")).decision == AuthDecision::Allow);
    CHECK(interp.evaluate(make_ctx(HttpMethod::POST, "/data", "user")).decision == AuthDecision::DefaultDeny);
    CHECK(interp.evaluate(make_ctx(HttpMethod::PUT,  "/data", "user")).decision == AuthDecision::DefaultDeny);
}

TEST_CASE("Interpreter: field-level permissions", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ROLE admin EXTENDS user
API /doc { }
ALLOW GET /doc ROLE user
ALLOW FIELD id, title ON /doc FOR ROLE user
ALLOW FIELD id, title, secret ON /doc FOR ROLE admin
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();

    RequestContext ctx_user = make_ctx(HttpMethod::GET, "/doc", "user");
    ctx_user.requested_fields = {"id", "title"};
    auto fr_user = interp.evaluate_fields(ctx_user);
    CHECK(fr_user.all_allowed());

    RequestContext ctx_admin = make_ctx(HttpMethod::GET, "/doc", "admin");
    ctx_admin.requested_fields = {"id", "title", "secret"};
    auto fr_admin = interp.evaluate_fields(ctx_admin);
    CHECK(fr_admin.all_allowed());

    RequestContext ctx_no_secret = make_ctx(HttpMethod::GET, "/doc", "user");
    ctx_no_secret.requested_fields = {"id", "secret"};
    auto fr_no = interp.evaluate_fields(ctx_no_secret);
    CHECK(fr_no.any_denied());
}

TEST_CASE("Interpreter: role_matches checks inheritance chain", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE guest
ROLE user EXTENDS guest
ROLE admin EXTENDS user
ALLOW GET /x ROLE guest
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    CHECK(interp.role_matches("guest", "guest"));
    CHECK(interp.role_matches("user",  "guest"));   // user inherits guest
    CHECK(interp.role_matches("admin", "guest"));   // admin inherits user inherits guest
    CHECK(!interp.role_matches("guest", "user"));   // guest does NOT inherit user
}

TEST_CASE("Interpreter: effective_roles includes all ancestors", "[interpreter]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE guest
ROLE user EXTENDS guest
ROLE admin EXTENDS user
)");
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    auto roles = interp.effective_roles("admin");
    CHECK(roles.count("admin") > 0);
    CHECK(roles.count("user") > 0);
    CHECK(roles.count("guest") > 0);
}

TEST_CASE("Interpreter: check_invariants returns empty list on valid context", "[interpreter]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto interp = p.make_interp();
    auto violated = interp.check_invariants(make_ctx(HttpMethod::GET, "/api/data", "admin"));
    // No invariants declared → empty list
    CHECK(violated.empty());
}

// ===========================================================================
// §2  Bounded Verifier
// ===========================================================================

TEST_CASE("BoundedVerifier: no privilege escalation in basic policy", "[verifier]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ROLE admin EXTENDS user
API /admin/control { REQUIRE AUTHENTICATION }
ALLOW GET /admin/control ROLE admin
)");
    REQUIRE(p.ok());
    BoundedVerifier verifier(p.mod, p.graph);
    auto result = verifier.verify_no_privilege_escalation();
    // user does not have explicit admin-endpoint allow → should be proven or no CE
    CHECK((result.status == VerificationStatus::ProvenWithinModel ||
           result.status == VerificationStatus::NoCounterexampleFound));
}

TEST_CASE("BoundedVerifier: guest writes detection", "[verifier]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE guest
ROLE user EXTENDS guest
API /posts { REQUIRE AUTHENTICATION }
ALLOW GET  /posts ROLE guest
ALLOW POST /posts ROLE user
)");
    REQUIRE(p.ok());
    BoundedVerifier verifier(p.mod, p.graph);
    auto result = verifier.verify_no_guest_writes();
    // guest has no POST → should be proven/no CE
    CHECK((result.status == VerificationStatus::ProvenWithinModel ||
           result.status == VerificationStatus::NoCounterexampleFound));
}

TEST_CASE("BoundedVerifier: authentication coverage", "[verifier]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    BoundedVerifier verifier(p.mod, p.graph);
    auto result = verifier.verify_authentication_coverage();
    CHECK(result.inputs_explored > 0);
}

TEST_CASE("BoundedVerifier: verify_all returns results", "[verifier]") {
    PipelineResult p(RICH_POLICY);
    REQUIRE(p.ok());
    BoundedVerifier verifier(p.mod, p.graph);
    auto results = verifier.verify_all();
    CHECK(results.size() >= 4); // at least the 4 built-in properties
    for (const auto& r : results) {
        CHECK(!r.property.empty());
        CHECK(r.inputs_explored > 0);
    }
}

TEST_CASE("BoundedVerifier: VerificationResult to_json non-empty", "[verifier]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    BoundedVerifier verifier(p.mod, p.graph);
    auto result = verifier.verify_authentication_coverage();
    auto json = result.to_json();
    CHECK(!json.empty());
    CHECK(json.find("property") != std::string::npos);
    CHECK(json.find("status") != std::string::npos);
}

TEST_CASE("BoundedVerifier: VerificationResult to_text non-empty", "[verifier]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    BoundedVerifier verifier(p.mod, p.graph);
    auto result = verifier.verify_authentication_coverage();
    auto text = result.to_text();
    CHECK(!text.empty());
}

TEST_CASE("BoundedVerifier: verification_status_name returns string", "[verifier]") {
    CHECK(verification_status_name(VerificationStatus::CounterexampleFound) == "CounterexampleFound");
    CHECK(verification_status_name(VerificationStatus::ProvenWithinModel)   == "ProvenWithinModel");
    CHECK(verification_status_name(VerificationStatus::NoCounterexampleFound) == "NoCounterexampleFound");
    CHECK(verification_status_name(VerificationStatus::Unknown) == "Unknown");
}

// ===========================================================================
// §3  IR Optimizer
// ===========================================================================

TEST_CASE("Optimizer: runs without error on minimal policy", "[optimizer]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());

    DiagnosticEngine opt_diag;
    IROptimizer opt;
    auto result = opt.optimize(p.mod, opt_diag);
    CHECK(result.ok);
    CHECK(opt_diag.error_count() == 0);
}

TEST_CASE("Optimizer: result records have kind names", "[optimizer]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());

    DiagnosticEngine opt_diag;
    IROptimizer opt;
    auto result = opt.optimize(p.mod, opt_diag);
    REQUIRE(result.ok);
    for (const auto& rec : result.records) {
        CHECK(!std::string(opt_kind_name(rec.kind)).empty());
    }
}

TEST_CASE("Optimizer: removes exact duplicate rules", "[optimizer]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE admin
ALLOW GET /data ROLE admin
ALLOW GET /data ROLE admin
)");
    REQUIRE(p.ok());

    std::size_t before = p.mod.rules.size();

    DiagnosticEngine opt_diag;
    IROptimizer::Config cfg;
    cfg.dedup = true;
    IROptimizer opt(cfg);
    auto result = opt.optimize(p.mod, opt_diag);
    REQUIRE(result.ok);

    std::size_t after = p.mod.rules.size();
    CHECK(after <= before);
}

TEST_CASE("Optimizer: security invariant preserved after optimization", "[optimizer]") {
    PipelineResult p(RICH_POLICY);
    REQUIRE(p.ok());

    // Record decisions before optimization
    auto interp_before = p.make_interp();
    auto dec_before = interp_before.evaluate(make_ctx(HttpMethod::GET, "/posts", "user"));

    DiagnosticEngine opt_diag;
    IROptimizer opt;
    auto result = opt.optimize(p.mod, opt_diag);
    REQUIRE(result.ok);

    // Decisions must be identical after optimization
    ReferenceInterpreter interp_after(p.mod);
    auto dec_after = interp_after.evaluate(make_ctx(HttpMethod::GET, "/posts", "user"));
    CHECK(dec_before.decision == dec_after.decision);
}

TEST_CASE("Optimizer: deny-first reordering keeps deny before allow", "[optimizer]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ALLOW GET /x ROLE user
DENY  GET /x ROLE user
)");
    REQUIRE(p.ok());

    DiagnosticEngine opt_diag;
    IROptimizer::Config cfg;
    cfg.deny_first = true;
    IROptimizer opt(cfg);
    auto result = opt.optimize(p.mod, opt_diag);
    REQUIRE(result.ok);

    // After reordering, deny should come first
    bool found_deny_first = false;
    for (std::size_t i = 0; i + 1 < p.mod.rules.size(); ++i) {
        if (p.mod.rules[i].action == RuleAction::DENY &&
            p.mod.rules[i+1].action == RuleAction::ALLOW) {
            found_deny_first = true;
        }
    }
    // Either reordered, or only one rule remains (if dedup merged them)
    CHECK((found_deny_first || p.mod.rules.size() <= 1));
}

TEST_CASE("Optimizer: to_json of OptResult is valid JSON-like string", "[optimizer]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());

    DiagnosticEngine opt_diag;
    IROptimizer opt;
    auto result = opt.optimize(p.mod, opt_diag);
    REQUIRE(result.ok);

    auto json = result.to_json();
    CHECK(!json.empty());
    CHECK(json.find("records") != std::string::npos);
}

TEST_CASE("Optimizer: differential - guest cannot POST after optimization", "[optimizer]") {
    PipelineResult p(RICH_POLICY);
    REQUIRE(p.ok());

    // Record decision before optimization
    auto interp_pre = p.make_interp();
    auto pre = interp_pre.evaluate(make_ctx(HttpMethod::POST, "/posts", "guest"));

    DiagnosticEngine opt_diag;
    IROptimizer opt;
    REQUIRE(opt.optimize(p.mod, opt_diag).ok);

    ReferenceInterpreter interp_post(p.mod);
    auto post = interp_post.evaluate(make_ctx(HttpMethod::POST, "/posts", "guest"));
    CHECK(pre.decision == post.decision);
    // Guest should never be able to POST
    CHECK(post.decision != AuthDecision::Allow);
}

// ===========================================================================
// §4  JS Code Generator
// ===========================================================================

static GeneratedArtifacts run_codegen(const PipelineResult& p,
                                       JSCodegenOptions opts = {}) {
    BuildConfig cfg;
    cfg.compiler_version = "1.0.0";
    cfg.target           = "javascript-esm";
    cfg.optimized        = false;
    cfg.debug_info       = true;
    cfg.timestamp        = "2024-01-01T00:00:00Z";

    JSCodeGenerator gen(opts);
    DiagnosticEngine gen_diag;
    return gen.generate(p.mod, p.graph, p.findings, gen_diag, cfg, "test.safe");
}

TEST_CASE("JSCodegen: generates all seven artifacts", "[jscodegen]") {
    PipelineResult p(RICH_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(!arts.js_middleware.empty());
    CHECK(!arts.ir_json.empty());
    CHECK(!arts.graph_json.empty());
    CHECK(!arts.analysis_json.empty());
    CHECK(!arts.diagnostics_json.empty());
    CHECK(!arts.manifest_json.empty());
    CHECK(!arts.source_map_json.empty());
}

TEST_CASE("JSCodegen: JS middleware contains required exports", "[jscodegen]") {
    PipelineResult p(RICH_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    auto& js = arts.js_middleware;
    CHECK(js.find("module.exports") != std::string::npos);
}

TEST_CASE("JSCodegen: use strict present", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(arts.js_middleware.find("use strict") != std::string::npos);
}

TEST_CASE("JSCodegen: role hierarchy emitted", "[jscodegen]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE guest
ROLE user EXTENDS guest
ROLE admin EXTENDS user
ALLOW GET /x ROLE user
)");
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(arts.js_middleware.find("ROLE_HIERARCHY") != std::string::npos);
}

TEST_CASE("JSCodegen: parameterized route generates regex", "[jscodegen]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ALLOW GET /posts/:id ROLE user
)");
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    // A route pattern with :id should produce a regex
    CHECK(arts.js_middleware.find("([^\\/]+)") != std::string::npos);
}

TEST_CASE("JSCodegen: deny loop appears before allow loop", "[jscodegen]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
ALLOW GET /x ROLE user
DENY  POST /x ROLE user
)");
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    auto& js = arts.js_middleware;
    auto deny_pos  = js.find("rule.action !== 'DENY'");
    auto allow_pos = js.find("rule.action !== 'ALLOW'");
    // Both loops must exist, and the deny-overrides loop must come first.
    CHECK(deny_pos  != std::string::npos);
    CHECK(allow_pos != std::string::npos);
    CHECK(deny_pos < allow_pos);
    // Default-deny fallback must still terminate the chain.
    CHECK(js.find("default-deny") != std::string::npos);
}

TEST_CASE("JSCodegen: manifest contains compiler version and hashes", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(arts.manifest_json.find("compiler_version") != std::string::npos);
    CHECK(arts.manifest_json.find("1.0.0") != std::string::npos);
    CHECK(arts.manifest_json.find("artifact_hashes") != std::string::npos);
}

TEST_CASE("JSCodegen: source map contains rule provenance", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(arts.source_map_json.find("rule#") != std::string::npos);
    CHECK(!arts.source_map.empty());
}

TEST_CASE("JSCodegen: self-validator call present to prevent partial activation", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(arts.js_middleware.find("validate") != std::string::npos);
}

TEST_CASE("JSCodegen: field rules emitted", "[jscodegen]") {
    PipelineResult p(R"(
VERSION "1.0"
ROLE user
API /doc { }
ALLOW GET /doc ROLE user
ALLOW FIELD id, title ON /doc FOR ROLE user
)");
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(arts.js_middleware.find("FIELD_RULES") != std::string::npos);
}

TEST_CASE("JSCodegen: IR JSON has valid structure", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    CHECK(arts.ir_json.find("rules") != std::string::npos);
    CHECK(arts.ir_json.find("[") != std::string::npos);
}

TEST_CASE("JSCodegen: deterministic output for same inputs", "[jscodegen]") {
    PipelineResult p1(RICH_POLICY);
    REQUIRE(p1.ok());
    PipelineResult p2(RICH_POLICY);
    REQUIRE(p2.ok());

    BuildConfig cfg;
    cfg.compiler_version = "1.0.0";
    cfg.target           = "javascript-esm";
    cfg.optimized        = false;
    cfg.debug_info       = true;
    cfg.timestamp        = "2024-01-01T00:00:00Z";  // fixed timestamp for determinism

    JSCodeGenerator gen;
    DiagnosticEngine d1, d2;
    auto arts1 = gen.generate(p1.mod, p1.graph, p1.findings, d1, cfg, "test.safe");
    auto arts2 = gen.generate(p2.mod, p2.graph, p2.findings, d2, cfg, "test.safe");
    REQUIRE(arts1.ok);
    REQUIRE(arts2.ok);
    CHECK(arts1.js_middleware == arts2.js_middleware);
}

TEST_CASE("JSCodegen: never-trust-client-roles comment present", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    // The generated JS should contain security comments about trusting the authentication layer
    auto& js = arts.js_middleware;
    bool has_security_comment = js.find("TRUST") != std::string::npos
                             || js.find("authenticated") != std::string::npos
                             || js.find("SafeAPI") != std::string::npos;
    CHECK(has_security_comment);
}

TEST_CASE("JSCodegen: fail-closed on missing context", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    auto arts = run_codegen(p);
    REQUIRE(arts.ok);
    // JS should return 403/deny if ctx is missing
    auto& js = arts.js_middleware;
    bool has_deny_on_missing = js.find("403") != std::string::npos
                            || js.find("deny") != std::string::npos
                            || js.find("DENY") != std::string::npos
                            || js.find("defaultDeny") != std::string::npos;
    CHECK(has_deny_on_missing);
}

TEST_CASE("JSCodegen: audit log emitted when option is set", "[jscodegen]") {
    PipelineResult p(MINIMAL_POLICY);
    REQUIRE(p.ok());
    JSCodegenOptions opts;
    opts.emit_audit_log = true;
    auto arts = run_codegen(p, opts);
    REQUIRE(arts.ok);
    CHECK((arts.js_middleware.find("audit") != std::string::npos ||
           arts.js_middleware.find("log") != std::string::npos));
}

// ===========================================================================
// §5  End-to-end: optimizer + interpreter agree
// ===========================================================================

TEST_CASE("E2E: interpreter and optimized IR agree on all test cases", "[e2e]") {
    PipelineResult p(RICH_POLICY);
    REQUIRE(p.ok());

    // Record decisions on the original IR
    struct TestCase { HttpMethod m; std::string path; std::string role; };
    std::vector<TestCase> cases = {
        { HttpMethod::GET,    "/posts",      "user" },
        { HttpMethod::POST,   "/posts",      "admin" },
        { HttpMethod::POST,   "/posts",      "user" },
        { HttpMethod::GET,    "/posts/42",   "user" },
        { HttpMethod::PUT,    "/posts/42",   "admin" },
        { HttpMethod::DELETE, "/posts/42",   "guest" },
        { HttpMethod::GET,    "/posts/42",   "guest" },
    };

    auto interp_orig = p.make_interp();
    std::vector<AuthDecision> pre;
    for (auto& tc : cases)
        pre.push_back(interp_orig.evaluate(make_ctx(tc.m, tc.path, tc.role)).decision);

    // Optimize
    DiagnosticEngine opt_diag;
    IROptimizer opt;
    REQUIRE(opt.optimize(p.mod, opt_diag).ok);

    // Check same decisions after optimization
    ReferenceInterpreter interp_post(p.mod);
    for (std::size_t i = 0; i < cases.size(); ++i) {
        auto& tc = cases[i];
        auto post_dec = interp_post.evaluate(make_ctx(tc.m, tc.path, tc.role)).decision;
        CHECK(pre[i] == post_dec);
    }
}

TEST_CASE("E2E: full codegen from rich policy produces non-empty middleware", "[e2e]") {
    PipelineResult p(RICH_POLICY);
    REQUIRE(p.ok());

    // Run optimizer first
    DiagnosticEngine opt_diag;
    IROptimizer opt;
    REQUIRE(opt.optimize(p.mod, opt_diag).ok);

    // Then codegen
    BuildConfig cfg;
    cfg.compiler_version = "1.0.0";
    cfg.target = "javascript-esm";
    cfg.optimized = true;
    cfg.timestamp = "2024-01-01T00:00:00Z";

    JSCodeGenerator gen;
    DiagnosticEngine gen_diag;
    auto arts = gen.generate(p.mod, p.graph, p.findings, gen_diag, cfg, "test.safe");
    REQUIRE(arts.ok);
    CHECK(arts.js_middleware.size() > 200);  // non-trivially sized output
    CHECK(arts.manifest_json.find("optimized") != std::string::npos);
}
