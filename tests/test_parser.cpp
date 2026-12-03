// tests/test_parser.cpp – Unit tests for SafeAPI recursive-descent parser and AST.
// C++20 | SafeAPI compiler front-end

#include <catch2/catch_test_macros.hpp>
#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "source_file.hpp"

using namespace safeapi;

static Program parse_policy_string(const std::string& input, DiagnosticEngine* out_diag = nullptr) {
    auto sf = SourceFile::from_string(input, "test.safe");
    DiagnosticEngine local_diag(sf);
    DiagnosticEngine& diag = out_diag ? *out_diag : local_diag;
    if (out_diag) diag.set_source_file(sf);

    Lexer lexer(sf, diag);
    auto tokens = lexer.tokenize();

    Parser parser(std::move(tokens), diag);
    return parser.parse();
}

TEST_CASE("Parser parses VERSION and IMPORT declarations", "[parser]") {
    std::string src = "VERSION \"1.0.0\"\nIMPORT \"common-roles.safe\"\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 2);

    auto* ver = dynamic_cast<VersionDecl*>(prog.statements[0].get());
    REQUIRE(ver != nullptr);
    REQUIRE(ver->version == "1.0.0");
    REQUIRE(ver->span.start.line == 1);

    auto* imp = dynamic_cast<ImportDecl*>(prog.statements[1].get());
    REQUIRE(imp != nullptr);
    REQUIRE(imp->path == "common-roles.safe");
    REQUIRE(imp->span.start.line == 2);
}

TEST_CASE("Parser parses POLICY declaration with metadata", "[parser]") {
    std::string src = "POLICY api_security {\n"
                      "    version: \"2.1\",\n"
                      "    priority: 10\n"
                      "}\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 1);

    auto* pol = dynamic_cast<PolicyDecl*>(prog.statements[0].get());
    REQUIRE(pol != nullptr);
    REQUIRE(pol->name == "api_security");
    REQUIRE(pol->metadata.size() == 2);
    REQUIRE(pol->metadata[0].key == "version");
    REQUIRE(pol->metadata[1].key == "priority");
}

TEST_CASE("Parser parses ROLE declarations with inheritance and body", "[parser]") {
    std::string src = "ROLE guest\n"
                      "ROLE user EXTENDS guest\n"
                      "ROLE admin EXTENDS user, manager {\n"
                      "    DESCRIPTION \"Administrator role\"\n"
                      "    PERMISSIONS { read, write, delete }\n"
                      "}\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 3);

    auto* r1 = dynamic_cast<RoleDecl*>(prog.statements[0].get());
    REQUIRE(r1 != nullptr);
    REQUIRE(r1->name == "guest");
    REQUIRE(r1->extends_list.empty());

    auto* r2 = dynamic_cast<RoleDecl*>(prog.statements[1].get());
    REQUIRE(r2 != nullptr);
    REQUIRE(r2->name == "user");
    REQUIRE(r2->extends_list == std::vector<std::string>{"guest"});

    auto* r3 = dynamic_cast<RoleDecl*>(prog.statements[2].get());
    REQUIRE(r3 != nullptr);
    REQUIRE(r3->name == "admin");
    REQUIRE(r3->extends_list == std::vector<std::string>{"user", "manager"});
    REQUIRE(r3->properties.size() == 2);
    REQUIRE(r3->properties[0].kind == RoleDecl::Property::Kind::Description);
    REQUIRE(r3->properties[0].description == "Administrator role");
    REQUIRE(r3->properties[1].kind == RoleDecl::Property::Kind::Permissions);
    REQUIRE(r3->properties[1].permissions == std::vector<std::string>{"read", "write", "delete"});
}

TEST_CASE("Parser parses RESOURCE declarations with fields and constraints", "[parser]") {
    std::string src = "RESOURCE Document {\n"
                      "    id: string { required }\n"
                      "    count: number\n"
                      "    ownerId: string { required, owner: user }\n"
                      "    visibility: string { visibility: public }\n"
                      "    createdAt: date\n"
                      "    tags: array\n"
                      "    meta: object\n"
                      "}\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 1);

    auto* res = dynamic_cast<ResourceDecl*>(prog.statements[0].get());
    REQUIRE(res != nullptr);
    REQUIRE(res->name == "Document");
    REQUIRE(res->fields.size() == 7);

    REQUIRE(res->fields[0].name == "id");
    REQUIRE(res->fields[0].type == "string");
    REQUIRE(res->fields[0].constraints.size() == 1);
    REQUIRE(res->fields[0].constraints[0].kind == ResourceField::Constraint::Kind::Required);

    REQUIRE(res->fields[1].name == "count");
    REQUIRE(res->fields[1].type == "number");

    REQUIRE(res->fields[2].name == "ownerId");
    REQUIRE(res->fields[2].constraints.size() == 2);
    REQUIRE(res->fields[2].constraints[1].kind == ResourceField::Constraint::Kind::Owner);
    REQUIRE(res->fields[2].constraints[1].value == "user");

    REQUIRE(res->fields[3].name == "visibility");
    REQUIRE(res->fields[3].constraints[0].kind == ResourceField::Constraint::Kind::Visibility);
    REQUIRE(res->fields[3].constraints[0].value == "public");

    REQUIRE(res->fields[4].name == "createdAt");
    REQUIRE(res->fields[4].type == "date");

    REQUIRE(res->fields[5].name == "tags");
    REQUIRE(res->fields[5].type == "array");

    REQUIRE(res->fields[6].name == "meta");
    REQUIRE(res->fields[6].type == "object");
}

TEST_CASE("Parser parses API endpoint declarations (braced and unbraced)", "[parser]") {
    SECTION("Braced endpoint") {
        std::string src = "API /documents/:id {\n"
                          "    REQUIRE AUTHENTICATION\n"
                          "    RATE_LIMIT 100 PER MINUTE\n"
                          "    DESCRIPTION \"Documents endpoint\"\n"
                          "}\n";
        DiagnosticEngine diag;
        auto prog = parse_policy_string(src, &diag);

        REQUIRE(!diag.has_errors());
        REQUIRE(prog.statements.size() == 1);

        auto* ep = dynamic_cast<EndpointDecl*>(prog.statements[0].get());
        REQUIRE(ep != nullptr);
        REQUIRE(ep->route.render() == "/documents/:id");
        REQUIRE(ep->route.segments.size() == 2);
        REQUIRE(ep->route.segments[1].kind == PathSegment::Kind::Param);
        REQUIRE(ep->route.segments[1].name == "id");
        REQUIRE(ep->require_auth == true);
        REQUIRE(ep->rate_limit.has_value());
        REQUIRE(ep->rate_limit->rate == 100.0);
        REQUIRE(ep->rate_limit->unit == "MINUTE");
        REQUIRE(ep->description == "Documents endpoint");
    }

    SECTION("Unbraced endpoint") {
        std::string src = "API /users\nREQUIRE AUTHENTICATION\n";
        DiagnosticEngine diag;
        auto prog = parse_policy_string(src, &diag);

        REQUIRE(!diag.has_errors());
        REQUIRE(prog.statements.size() == 1);

        auto* ep = dynamic_cast<EndpointDecl*>(prog.statements[0].get());
        REQUIRE(ep != nullptr);
        REQUIRE(ep->route.render() == "/users");
        REQUIRE(ep->require_auth == true);
    }
}

TEST_CASE("Parser parses ALLOW and DENY rules", "[parser]") {
    std::string src = "ALLOW GET /users ROLE guest, user\n"
                      "DENY DELETE /documents/:id ROLE guest\n"
                      "ALLOW * /admin/* ROLE admin\n"
                      "ALLOW PUT /posts/:id ROLE editor IF post.ownerId == request.user.id\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 4);

    auto* r1 = dynamic_cast<RuleStmt*>(prog.statements[0].get());
    REQUIRE(r1 != nullptr);
    REQUIRE(r1->action == RuleAction::ALLOW);
    REQUIRE(r1->method == HttpMethod::GET);
    REQUIRE(r1->route.render() == "/users");
    REQUIRE(r1->roles == std::vector<std::string>{"guest", "user"});
    REQUIRE(r1->condition == nullptr);

    auto* r2 = dynamic_cast<RuleStmt*>(prog.statements[1].get());
    REQUIRE(r2 != nullptr);
    REQUIRE(r2->action == RuleAction::DENY);
    REQUIRE(r2->method == HttpMethod::DELETE);
    REQUIRE(r2->route.render() == "/documents/:id");
    REQUIRE(r2->roles == std::vector<std::string>{"guest"});

    auto* r3 = dynamic_cast<RuleStmt*>(prog.statements[2].get());
    REQUIRE(r3 != nullptr);
    REQUIRE(r3->method == HttpMethod::ALL);
    REQUIRE(r3->route.render() == "/admin/*");
    REQUIRE(r3->roles == std::vector<std::string>{"admin"});

    auto* r4 = dynamic_cast<RuleStmt*>(prog.statements[3].get());
    REQUIRE(r4 != nullptr);
    REQUIRE(r4->condition != nullptr);
    auto* bin = dynamic_cast<BinaryExpr*>(r4->condition.get());
    REQUIRE(bin != nullptr);
    REQUIRE(bin->op == TokenKind::EQUAL_EQUAL);
}

TEST_CASE("Parser parses contextual route inheritance", "[parser]") {
    std::string src = "API /posts\n"
                      "ALLOW GET ROLE user, admin\n"
                      "ALLOW POST ROLE admin\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 3);

    auto* r1 = dynamic_cast<RuleStmt*>(prog.statements[1].get());
    REQUIRE(r1 != nullptr);
    REQUIRE(r1->route.render() == "/posts");

    auto* r2 = dynamic_cast<RuleStmt*>(prog.statements[2].get());
    REQUIRE(r2 != nullptr);
    REQUIRE(r2->route.render() == "/posts");
}

TEST_CASE("Parser parses FIELD permissions", "[parser]") {
    std::string src = "ALLOW FIELD id, title ON /documents/:id FOR ROLE guest\n"
                      "DENY FIELD ownerId, metadata ON /documents/:id FOR ROLE viewer, editor\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 2);

    auto* f1 = dynamic_cast<FieldPermissionStmt*>(prog.statements[0].get());
    REQUIRE(f1 != nullptr);
    REQUIRE(f1->action == RuleAction::ALLOW);
    REQUIRE(f1->fields.size() == 2);
    REQUIRE(f1->fields[0].field == "id");
    REQUIRE(f1->fields[1].field == "title");
    REQUIRE(f1->route.render() == "/documents/:id");
    REQUIRE(f1->roles == std::vector<std::string>{"guest"});

    auto* f2 = dynamic_cast<FieldPermissionStmt*>(prog.statements[1].get());
    REQUIRE(f2 != nullptr);
    REQUIRE(f2->action == RuleAction::DENY);
    REQUIRE(f2->roles == std::vector<std::string>{"viewer", "editor"});
}

TEST_CASE("Parser parses OWNER and INVARIANT declarations", "[parser]") {
    std::string src = "OWNER user CAN read, write, delete ON Document\n"
                      "INVARIANT secure_path {\n"
                      "    NOT (request.path.startsWith(\"/admin\") AND request.authenticated == false)\n"
                      "}\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 2);

    auto* own = dynamic_cast<OwnershipRule*>(prog.statements[0].get());
    REQUIRE(own != nullptr);
    REQUIRE(own->owner_role == "user");
    REQUIRE(own->actions == std::vector<std::string>{"read", "write", "delete"});
    REQUIRE(own->resource == "Document");

    auto* inv = dynamic_cast<InvariantDecl*>(prog.statements[1].get());
    REQUIRE(inv != nullptr);
    REQUIRE(inv->name == "secure_path");
    REQUIRE(inv->condition != nullptr);
    auto* un = dynamic_cast<UnaryExpr*>(inv->condition.get());
    REQUIRE(un != nullptr);
}

TEST_CASE("Parser parses TEST blocks", "[parser]") {
    std::string src = "TEST \"Integration suite\" {\n"
                      "    REQUEST GET /health AS guest EXPECT ALLOW\n"
                      "    REQUEST POST /login WITH { user: \"alice\", pass: \"secret\" } EXPECT ALLOW\n"
                      "    REQUEST DELETE /admin AS guest EXPECT DENY\n"
                      "    REQUEST GET /not_found EXPECT STATUS 404\n"
                      "}\n";
    DiagnosticEngine diag;
    auto prog = parse_policy_string(src, &diag);

    REQUIRE(!diag.has_errors());
    REQUIRE(prog.statements.size() == 1);

    auto* t = dynamic_cast<TestDecl*>(prog.statements[0].get());
    REQUIRE(t != nullptr);
    REQUIRE(t->description == "Integration suite");
    REQUIRE(t->cases.size() == 4);

    REQUIRE(t->cases[0].method == HttpMethod::GET);
    REQUIRE(t->cases[0].route.render() == "/health");
    REQUIRE(t->cases[0].as_role == "guest");
    REQUIRE(t->cases[0].expect_kind == TestCase::ExpectKind::Allow);

    REQUIRE(t->cases[1].method == HttpMethod::POST);
    REQUIRE(t->cases[1].with_data.size() == 2);
    REQUIRE(t->cases[1].with_data[0].key == "user");

    REQUIRE(t->cases[2].expect_kind == TestCase::ExpectKind::Deny);

    REQUIRE(t->cases[3].expect_kind == TestCase::ExpectKind::Status);
    REQUIRE(t->cases[3].expect_status == "404");
}

TEST_CASE("Parser respects operator precedence in expressions", "[parser]") {
    SECTION("OR has lower precedence than AND: a OR b AND c") {
        std::string src = "INVARIANT p { a OR b AND c }\n";
        DiagnosticEngine diag;
        auto prog = parse_policy_string(src, &diag);
        REQUIRE(!diag.has_errors());

        auto* inv = dynamic_cast<InvariantDecl*>(prog.statements[0].get());
        auto* root = dynamic_cast<BinaryExpr*>(inv->condition.get());
        REQUIRE(root != nullptr);
        REQUIRE(root->op == TokenKind::OR);

        auto* right = dynamic_cast<BinaryExpr*>(root->rhs.get());
        REQUIRE(right != nullptr);
        REQUIRE(right->op == TokenKind::AND);
    }

    SECTION("Parentheses override precedence: (a OR b) AND c") {
        std::string src = "INVARIANT p { (a OR b) AND c }\n";
        DiagnosticEngine diag;
        auto prog = parse_policy_string(src, &diag);
        REQUIRE(!diag.has_errors());

        auto* inv = dynamic_cast<InvariantDecl*>(prog.statements[0].get());
        auto* root = dynamic_cast<BinaryExpr*>(inv->condition.get());
        REQUIRE(root != nullptr);
        REQUIRE(root->op == TokenKind::AND);

        auto* left_grp = dynamic_cast<GroupExpr*>(root->lhs.get());
        REQUIRE(left_grp != nullptr);
        auto* inner = dynamic_cast<BinaryExpr*>(left_grp->inner.get());
        REQUIRE(inner != nullptr);
        REQUIRE(inner->op == TokenKind::OR);
    }

    SECTION("Comparison binds tighter than AND: a == 1 AND b > 2") {
        std::string src = "INVARIANT p { a == 1 AND b > 2 }\n";
        DiagnosticEngine diag;
        auto prog = parse_policy_string(src, &diag);
        REQUIRE(!diag.has_errors());

        auto* inv = dynamic_cast<InvariantDecl*>(prog.statements[0].get());
        auto* root = dynamic_cast<BinaryExpr*>(inv->condition.get());
        REQUIRE(root != nullptr);
        REQUIRE(root->op == TokenKind::AND);

        auto* left = dynamic_cast<BinaryExpr*>(root->lhs.get());
        REQUIRE(left != nullptr);
        REQUIRE(left->op == TokenKind::EQUAL_EQUAL);

        auto* right = dynamic_cast<BinaryExpr*>(root->rhs.get());
        REQUIRE(right != nullptr);
        REQUIRE(right->op == TokenKind::GREATER);
    }

    SECTION("NOT binds tighter than AND: NOT a AND b") {
        std::string src = "INVARIANT p { NOT a AND b }\n";
        DiagnosticEngine diag;
        auto prog = parse_policy_string(src, &diag);
        REQUIRE(!diag.has_errors());

        auto* inv = dynamic_cast<InvariantDecl*>(prog.statements[0].get());
        auto* root = dynamic_cast<BinaryExpr*>(inv->condition.get());
        REQUIRE(root != nullptr);
        REQUIRE(root->op == TokenKind::AND);

        auto* un = dynamic_cast<UnaryExpr*>(root->lhs.get());
        REQUIRE(un != nullptr);
    }
}
