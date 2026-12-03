// tests/test_visitor.cpp – Unit tests for SafeAPI AST visitors and traversal interfaces.
// C++20 | SafeAPI compiler front-end

#include <catch2/catch_test_macros.hpp>
#include "ast.hpp"
#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "source_file.hpp"

using namespace safeapi;

class CountingASTVisitor : public ASTVisitor {
public:
    int versions = 0;
    int imports  = 0;
    int policies = 0;
    int roles    = 0;
    int resources= 0;
    int endpoints= 0;
    int rules    = 0;
    int field_perms = 0;
    int ownerships = 0;
    int invariants = 0;
    int tests    = 0;

    void visit(const VersionDecl&)         override { ++versions; }
    void visit(const ImportDecl&)          override { ++imports; }
    void visit(const PolicyDecl&)          override { ++policies; }
    void visit(const RoleDecl&)            override { ++roles; }
    void visit(const ResourceDecl&)        override { ++resources; }
    void visit(const EndpointDecl&)        override { ++endpoints; }
    void visit(const RuleStmt&)            override { ++rules; }
    void visit(const FieldPermissionStmt&) override { ++field_perms; }
    void visit(const OwnershipRule&)       override { ++ownerships; }
    void visit(const InvariantDecl&)       override { ++invariants; }
    void visit(const TestDecl&)            override { ++tests; }
};

class CountingExprVisitor : public ExprVisitor {
public:
    int literals   = 0;
    int attributes = 0;
    int calls      = 0;
    int unaries    = 0;
    int binaries   = 0;
    int groups     = 0;

    void visit(const LiteralExpr&)      override { ++literals; }
    void visit(const AttributeExpr&)    override { ++attributes; }
    void visit(const FunctionCallExpr& e) override {
        ++calls;
        for (const auto& a : e.args) a->accept(*this);
    }
    void visit(const UnaryExpr& e)       override {
        ++unaries;
        if (e.operand) e.operand->accept(*this);
    }
    void visit(const BinaryExpr& e)      override {
        ++binaries;
        if (e.lhs) e.lhs->accept(*this);
        if (e.rhs) e.rhs->accept(*this);
    }
    void visit(const GroupExpr& e)       override {
        ++groups;
        if (e.inner) e.inner->accept(*this);
    }
};

TEST_CASE("ASTVisitor visits all statement nodes", "[visitor]") {
    std::string src = "VERSION \"1.0.0\"\n"
                      "IMPORT \"common.safe\"\n"
                      "POLICY p { version: \"1.0\" }\n"
                      "ROLE user\n"
                      "RESOURCE Doc { id: string }\n"
                      "API /docs { REQUIRE AUTHENTICATION }\n"
                      "ALLOW GET /docs ROLE user\n"
                      "ALLOW FIELD id ON /docs FOR ROLE user\n"
                      "OWNER user CAN read ON Doc\n"
                      "INVARIANT inv { true }\n"
                      "TEST \"suite\" { REQUEST GET /docs AS user EXPECT ALLOW }\n";

    auto sf = SourceFile::from_string(src, "visitor_test.safe");
    DiagnosticEngine diag(sf);
    Lexer lexer(sf, diag);
    Parser parser(lexer.tokenize(), diag);
    auto prog = parser.parse();

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 11);

    CountingASTVisitor visitor;
    prog.accept_all(visitor);

    REQUIRE(visitor.versions == 1);
    REQUIRE(visitor.imports == 1);
    REQUIRE(visitor.policies == 1);
    REQUIRE(visitor.roles == 1);
    REQUIRE(visitor.resources == 1);
    REQUIRE(visitor.endpoints == 1);
    REQUIRE(visitor.rules == 1);
    REQUIRE(visitor.field_perms == 1);
    REQUIRE(visitor.ownerships == 1);
    REQUIRE(visitor.invariants == 1);
    REQUIRE(visitor.tests == 1);
}

TEST_CASE("ExprVisitor visits all expression tree nodes", "[visitor]") {
    std::string src = "INVARIANT inv {\n"
                      "    NOT (request.path.startsWith(\"/docs\") AND (request.authenticated == false OR hasRole(\"admin\")))\n"
                      "}\n";

    auto sf = SourceFile::from_string(src, "expr_visitor_test.safe");
    DiagnosticEngine diag(sf);
    Lexer lexer(sf, diag);
    Parser parser(lexer.tokenize(), diag);
    auto prog = parser.parse();

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 1);

    auto* inv = dynamic_cast<InvariantDecl*>(prog.statements[0].get());
    REQUIRE(inv != nullptr);
    REQUIRE(inv->condition != nullptr);

    CountingExprVisitor expr_visitor;
    inv->condition->accept(expr_visitor);

    REQUIRE(expr_visitor.unaries == 1);     // NOT
    REQUIRE(expr_visitor.groups == 2);      // Outer (...) and inner (...)
    REQUIRE(expr_visitor.binaries == 3);    // AND, ==, OR
    REQUIRE(expr_visitor.calls == 2);       // startsWith, hasRole
    REQUIRE(expr_visitor.literals >= 3);    // "/docs", false, "admin"
    REQUIRE(expr_visitor.attributes >= 1);  // request.authenticated
}
