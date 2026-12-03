// tests/test_parser_recovery.cpp – Unit tests for SafeAPI syntax error detection,
// diagnostics reporting, and parser synchronization/recovery.
// C++20 | SafeAPI compiler front-end

#include <catch2/catch_test_macros.hpp>
#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "source_file.hpp"

using namespace safeapi;

static std::pair<Program, DiagnosticEngine> parse_with_diag(const std::string& input) {
    auto sf = SourceFile::from_string(input, "recovery_test.safe");
    DiagnosticEngine diag(sf);
    Lexer lexer(sf, diag);
    auto tokens = lexer.tokenize();
    Parser parser(std::move(tokens), diag);
    auto prog = parser.parse();
    return {std::move(prog), std::move(diag)};
}

TEST_CASE("Parser detects unexpected tokens at top level", "[recovery]") {
    std::string src = "@unexpected_token\n"
                      "ROLE admin\n";
    auto [prog, diag] = parse_with_diag(src);

    REQUIRE(diag.has_errors());
    // Parser must recover and parse the subsequent valid ROLE admin
    REQUIRE(prog.statements.size() == 1);
    auto* r = dynamic_cast<RoleDecl*>(prog.statements[0].get());
    REQUIRE(r != nullptr);
    REQUIRE(r->name == "admin");
}

TEST_CASE("Parser recovers from malformed ROLE declaration", "[recovery]") {
    std::string src = "ROLE ;\n"
                      "ROLE valid_user\n";
    auto [prog, diag] = parse_with_diag(src);

    REQUIRE(diag.has_errors());
    REQUIRE(prog.statements.size() >= 1);
    auto* r = dynamic_cast<RoleDecl*>(prog.statements.back().get());
    REQUIRE(r != nullptr);
    REQUIRE(r->name == "valid_user");
}

TEST_CASE("Parser recovers from malformed RESOURCE declaration", "[recovery]") {
    std::string src = "RESOURCE BadResource {\n"
                      "    unknown_field_without_type\n"
                      "}\n"
                      "ROLE next_role\n";
    auto [prog, diag] = parse_with_diag(src);

    REQUIRE(diag.has_errors());
    // Parser continues to parse next_role
    bool found_next_role = false;
    for (const auto& stmt : prog.statements) {
        if (auto* r = dynamic_cast<RoleDecl*>(stmt.get())) {
            if (r->name == "next_role") found_next_role = true;
        }
    }
    REQUIRE(found_next_role);
}

TEST_CASE("Parser recovers from missing closing braces", "[recovery]") {
    std::string src = "RESOURCE Unclosed {\n"
                      "    id: string\n"
                      "ROLE admin\n";
    auto [prog, diag] = parse_with_diag(src);

    REQUIRE(diag.has_errors());
    bool found_admin = false;
    for (const auto& stmt : prog.statements) {
        if (auto* r = dynamic_cast<RoleDecl*>(stmt.get())) {
            if (r->name == "admin") found_admin = true;
        }
    }
    REQUIRE(found_admin);
}

TEST_CASE("Parser recovers from malformed rule statements", "[recovery]") {
    std::string src = "ALLOW INVALID_HTTP_METHOD /users ROLE admin\n"
                      "ALLOW GET /users ROLE guest\n";
    auto [prog, diag] = parse_with_diag(src);

    REQUIRE(diag.has_errors());
    REQUIRE(prog.statements.size() >= 1);
    auto* valid_rule = dynamic_cast<RuleStmt*>(prog.statements.back().get());
    REQUIRE(valid_rule != nullptr);
    REQUIRE(valid_rule->action == RuleAction::ALLOW);
    REQUIRE(valid_rule->method == HttpMethod::GET);
    REQUIRE(valid_rule->roles == std::vector<std::string>{"guest"});
}

TEST_CASE("Parser detects unclosed parenthesis in expressions", "[recovery]") {
    std::string src = "INVARIANT unclosed {\n"
                      "    (a AND b\n"
                      "}\n"
                      "ROLE user\n";
    auto [prog, diag] = parse_with_diag(src);

    REQUIRE(diag.has_errors());
    bool found_user = false;
    for (const auto& stmt : prog.statements) {
        if (auto* r = dynamic_cast<RoleDecl*>(stmt.get())) {
            if (r->name == "user") found_user = true;
        }
    }
    REQUIRE(found_user);
}

TEST_CASE("Parser survives hostile deeply nested expressions", "[recovery]") {
    // Generate 150 opening parens and 150 closing parens (exceeds kMaxDepth = 128)
    std::string deep;
    deep += "INVARIANT hostile {\n    ";
    for (int i = 0; i < 150; ++i) deep += "(";
    deep += "true";
    for (int i = 0; i < 150; ++i) deep += ")";
    deep += "\n}\nROLE survivor\n";

    auto [prog, diag] = parse_with_diag(deep);

    REQUIRE(diag.has_errors());
    // Verify parser did not crash or hang, and parsed survivor
    bool found_survivor = false;
    for (const auto& stmt : prog.statements) {
        if (auto* r = dynamic_cast<RoleDecl*>(stmt.get())) {
            if (r->name == "survivor") found_survivor = true;
        }
    }
    REQUIRE(found_survivor);
}

TEST_CASE("DiagnosticEngine formats and renders human-readable errors", "[recovery]") {
    std::string src = "API\nROLE admin\n";
    auto [prog, diag] = parse_with_diag(src);

    REQUIRE(diag.has_errors());
    std::string rendered = diag.render();
    REQUIRE(!rendered.empty());
    REQUIRE(rendered.find("error") != std::string::npos);
}
