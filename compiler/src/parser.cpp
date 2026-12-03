// safeapi/parser.cpp – Recursive-descent parser implementation.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "parser.hpp"

#include <cassert>
#include <format>

namespace safeapi {

void Parser::record_trace(const std::string& action) {
    if (!trace_enabled_) return;
    if (trace_.size() >= 20000) { trace_truncated_ = true; return; }
    const auto& t = cur();
    trace_.push_back({action, trace_stack_.empty() ? "parse" : trace_stack_.back(),
        std::string(t.kind_name()), t.value, pos_, t.span.start.line,
        t.span.start.column, static_cast<int>(trace_stack_.size())});
}

// ===========================================================================
// Constructor
// ===========================================================================

Parser::Parser(std::vector<Token> tokens, DiagnosticEngine& diag)
    : tokens_(std::move(tokens)), diag_(diag) {
    // Guarantee there is always an END_OF_FILE token at the back
    if (tokens_.empty() || tokens_.back().kind != TokenKind::END_OF_FILE) {
        SourceSpan last = tokens_.empty() ? SourceSpan{} : tokens_.back().span;
        tokens_.push_back({TokenKind::END_OF_FILE, "", last});
    }
}

// ===========================================================================
// Navigation helpers
// ===========================================================================

const Token& Parser::cur() const {
    return tokens_[pos_];
}

const Token& Parser::peek(std::size_t n) const {
    std::size_t idx = pos_ + n;
    if (idx >= tokens_.size()) return tokens_.back();  // EOF
    return tokens_[idx];
}

bool Parser::at_end() const {
    return cur().kind == TokenKind::END_OF_FILE;
}

const Token& Parser::advance() {
    record_trace("Consume");
    const Token& t = cur();
    if (!at_end()) ++pos_;
    return t;
}

bool Parser::match(TokenKind k) {
    if (cur().kind == k) { advance(); return true; }
    return false;
}

template <typename... Ks>
bool Parser::match_any(Ks... ks) {
    if ((... || check(ks))) { advance(); return true; }
    return false;
}

const Token& Parser::expect(TokenKind k) {
    if (!check(k)) {
        record_trace("Expected " + std::string(token_kind_name(k)));
        diag_.expected(k, cur());
        // Return a synthetic token so callers don't crash.
        static thread_local Token synthetic;
        synthetic = {k, "", cur().span};
        return synthetic;
    }
    return advance();
}

std::optional<std::reference_wrapper<const Token>> Parser::try_consume(TokenKind k) {
    if (check(k)) return advance();
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// Error recovery
// ---------------------------------------------------------------------------

bool Parser::is_statement_start(TokenKind k) {
    switch (k) {
        case TokenKind::ALLOW:
        case TokenKind::DENY:
        case TokenKind::API:
        case TokenKind::ROLE:
        case TokenKind::RESOURCE:
        case TokenKind::POLICY:
        case TokenKind::IMPORT:
        case TokenKind::VERSION:
        case TokenKind::INVARIANT:
        case TokenKind::TEST:
        case TokenKind::OWNER:
        case TokenKind::END_OF_FILE:
            return true;
        default:
            return false;
    }
}

void Parser::synchronize() {
    TraceScope trace_scope(*this, "synchronize");
    // Advance until we find something that looks like a new statement.
    while (!at_end()) {
        if (is_statement_start(cur().kind)) return;
        // If we just passed a '}', stop there too.
        if (cur().kind == TokenKind::RBRACE) { advance(); return; }
        advance();
    }
}

// ===========================================================================
// Top-level parse
// ===========================================================================

Program Parser::parse() {
    TraceScope trace_scope(*this, "parse");
    Program prog;
    SourceLocation prog_start = cur().span.start;

    while (!at_end()) {
        if (is_statement_start(cur().kind) && cur().kind != TokenKind::END_OF_FILE) {
            try {
                auto stmt = parse_statement();
                if (stmt) prog.statements.push_back(std::move(stmt));
            } catch (...) {
                // Should not happen since we never throw, but just in case.
                synchronize();
            }
        } else {
            diag_.error(cur().span,
                        std::format("unexpected token '{}'; expected a statement",
                                    cur().value.empty() ? std::string(cur().kind_name())
                                                        : cur().value));
            synchronize();
        }
    }

    prog.span = {prog_start, cur().span.end};
    return prog;
}

// ===========================================================================
// Statement dispatch
// ===========================================================================

std::unique_ptr<ASTNode> Parser::parse_statement() {
    TraceScope trace_scope(*this, "parse_statement");
    switch (cur().kind) {
        case TokenKind::VERSION:   return parse_version();
        case TokenKind::IMPORT:    return parse_import();
        case TokenKind::POLICY:    return parse_policy();
        case TokenKind::ROLE:      return parse_role();
        case TokenKind::RESOURCE:  return parse_resource();
        case TokenKind::API:       return parse_endpoint();
        case TokenKind::ALLOW:
        case TokenKind::DENY:      return parse_rule_or_field_perm();
        case TokenKind::OWNER:     return parse_ownership();
        case TokenKind::INVARIANT: return parse_invariant();
        case TokenKind::TEST:      return parse_test();
        default:
            diag_.error(cur().span,
                        std::format("unexpected token '{}'",
                                    cur().value.empty() ? std::string(cur().kind_name())
                                                        : cur().value));
            synchronize();
            return nullptr;
    }
}

// ===========================================================================
// VERSION
// ===========================================================================

std::unique_ptr<VersionDecl> Parser::parse_version() {
    TraceScope trace_scope(*this, "parse_version");
    SourceLocation start = cur().span.start;
    expect(TokenKind::VERSION);
    const Token& str = expect(TokenKind::STRING_LITERAL);
    SourceSpan span{start, str.span.end};
    return std::make_unique<VersionDecl>(str.value, span);
}

// ===========================================================================
// IMPORT
// ===========================================================================

std::unique_ptr<ImportDecl> Parser::parse_import() {
    TraceScope trace_scope(*this, "parse_import");
    SourceLocation start = cur().span.start;
    expect(TokenKind::IMPORT);
    const Token& str = expect(TokenKind::STRING_LITERAL);
    SourceSpan span{start, str.span.end};
    return std::make_unique<ImportDecl>(str.value, span);
}

// ===========================================================================
// POLICY
// ===========================================================================

std::unique_ptr<PolicyDecl> Parser::parse_policy() {
    TraceScope trace_scope(*this, "parse_policy");
    SourceLocation start = cur().span.start;
    expect(TokenKind::POLICY);
    const Token& name_tok = expect(TokenKind::IDENTIFIER);
    SourceSpan name_span  = name_tok.span;
    SourceSpan span       = {start, name_tok.span.end};

    auto decl = std::make_unique<PolicyDecl>(name_tok.value, name_span, span);

    if (match(TokenKind::LBRACE)) {
        // metadata-entry { ',' metadata-entry }
        while (!check(TokenKind::RBRACE) && !at_end()) {
            // Recovery: missing closing brace
            if (is_statement_start(cur().kind)) {
                diag_.error(cur().span, "expected '}' to close POLICY body",
                            "add '}' before this line");
                break;
            }
            const Token& key_tok = expect(TokenKind::IDENTIFIER);
            expect(TokenKind::COLON);
            ExprPtr val = parse_primary_expr();
            if (!val) { synchronize(); break; }
            PolicyDecl::Entry entry;
            entry.key   = key_tok.value;
            entry.value = std::move(val);
            entry.span  = {key_tok.span.start, cur().span.start};
            decl->metadata.push_back(std::move(entry));
            if (!match(TokenKind::COMMA)) break;
        }
        const Token& rbrace = expect(TokenKind::RBRACE);
        decl->span = {start, rbrace.span.end};
    }

    return decl;
}

// ===========================================================================
// ROLE
// ===========================================================================

std::unique_ptr<RoleDecl> Parser::parse_role() {
    TraceScope trace_scope(*this, "parse_role");
    SourceLocation start = cur().span.start;
    expect(TokenKind::ROLE);
    const Token& name_tok = expect(TokenKind::IDENTIFIER);
    SourceSpan name_span  = name_tok.span;
    SourceSpan span       = {start, name_tok.span.end};

    auto decl = std::make_unique<RoleDecl>(name_tok.value, name_span, span);

    // Optional EXTENDS clause
    if (match(TokenKind::EXTENDS)) {
        std::vector<SourceSpan> ext_spans;
        decl->extends_list  = parse_identifier_list(&ext_spans);
        decl->extends_spans = std::move(ext_spans);
    }

    // Optional body
    if (match(TokenKind::LBRACE)) {
        while (!check(TokenKind::RBRACE) && !at_end()) {
            // Recovery: missing closing brace
            if (is_statement_start(cur().kind)) {
                diag_.error(cur().span, "expected '}' to close ROLE body",
                            "add '}' before this line");
                break;
            }
            RoleDecl::Property prop;
            if (check(TokenKind::DESCRIPTION)) {
                prop.kind = RoleDecl::Property::Kind::Description;
                prop.span.start = cur().span.start;
                advance();  // consume DESCRIPTION
                const Token& str = expect(TokenKind::STRING_LITERAL);
                prop.description = str.value;
                prop.span.end    = str.span.end;
            } else if (check(TokenKind::PERMISSIONS)) {
                prop.kind = RoleDecl::Property::Kind::Permissions;
                prop.span.start = cur().span.start;
                advance();  // consume PERMISSIONS
                expect(TokenKind::LBRACE);
                prop.permissions = parse_identifier_list(&prop.permission_spans);
                const Token& rb  = expect(TokenKind::RBRACE);
                prop.span.end    = rb.span.end;
            } else {
                diag_.error(cur().span,
                            std::format("expected DESCRIPTION or PERMISSIONS, found '{}'",
                                        cur().value.empty() ? std::string(cur().kind_name())
                                                            : cur().value));
                synchronize();
                break;
            }
            decl->properties.push_back(std::move(prop));
        }
        const Token& rb = expect(TokenKind::RBRACE);
        decl->span = {start, rb.span.end};
    }

    return decl;
}

// ===========================================================================
// RESOURCE
// ===========================================================================

ResourceField Parser::parse_resource_field() {
    TraceScope trace_scope(*this, "parse_resource_field");
    ResourceField field;
    const Token& name_tok = expect(TokenKind::IDENTIFIER);
    field.name      = name_tok.value;
    field.name_span = name_tok.span;
    field.span.start = name_tok.span.start;

    expect(TokenKind::COLON);

    // type: string, number, boolean, date, array, object, or identifier
    bool found_type = false;
    if (check(TokenKind::IDENTIFIER) || is_type_keyword(cur().kind)) {
        field.type      = cur().value.empty() ? std::string(token_kind_name(cur().kind)) : cur().value;
        field.type_span = cur().span;
        advance();
        found_type = true;
    }
    if (!found_type) {
        diag_.error(cur().span,
                    std::format("expected a field type, found '{}'",
                                cur().value.empty() ? std::string(cur().kind_name())
                                                    : cur().value),
                    "valid types: string, number, boolean, date, array, object");
        // Recovery: skip to next field or closing brace
        while (!at_end() && !check(TokenKind::RBRACE) &&
               !check(TokenKind::IDENTIFIER)) {
            advance();
        }
    }

    // Optional constraint block
    if (match(TokenKind::LBRACE)) {
        while (!check(TokenKind::RBRACE) && !at_end()) {
            ResourceField::Constraint con;
            con.span.start = cur().span.start;

            if (cur().kind == TokenKind::IDENTIFIER && cur().value == "required") {
                con.kind = ResourceField::Constraint::Kind::Required;
                advance();
                con.span.end = cur().span.start;
            } else if (cur().kind == TokenKind::IDENTIFIER && cur().value == "owner") {
                con.kind = ResourceField::Constraint::Kind::Owner;
                advance();
                expect(TokenKind::COLON);
                const Token& id = expect(TokenKind::IDENTIFIER);
                con.value    = id.value;
                con.span.end = id.span.end;
            } else if (cur().kind == TokenKind::IDENTIFIER && cur().value == "visibility") {
                con.kind = ResourceField::Constraint::Kind::Visibility;
                advance();
                expect(TokenKind::COLON);
                // visibility level is an identifier: public | private | protected
                const Token& vis = expect(TokenKind::IDENTIFIER);
                con.value    = vis.value;
                con.span.end = vis.span.end;
            } else {
                diag_.error(cur().span,
                            std::format("unknown constraint '{}'",
                                        cur().value.empty() ? std::string(cur().kind_name())
                                                            : cur().value),
                            "valid constraints: required, owner: <id>, visibility: <level>");
                advance();
            }
            field.constraints.push_back(std::move(con));
            if (!match(TokenKind::COMMA)) break;
        }
        const Token& rb = expect(TokenKind::RBRACE);
        field.span.end  = rb.span.end;
    } else {
        field.span.end = cur().span.start;
    }

    return field;
}

std::unique_ptr<ResourceDecl> Parser::parse_resource() {
    TraceScope trace_scope(*this, "parse_resource");
    SourceLocation start = cur().span.start;
    expect(TokenKind::RESOURCE);
    const Token& name_tok = expect(TokenKind::IDENTIFIER);
    SourceSpan name_span  = name_tok.span;

    auto decl = std::make_unique<ResourceDecl>(
        name_tok.value, name_span, SourceSpan{start, name_tok.span.end});

    expect(TokenKind::LBRACE);
    while (!check(TokenKind::RBRACE) && !at_end()) {
        // Recovery: if we see a new top-level statement, the '}' was likely forgotten
        if (is_statement_start(cur().kind)) {
            diag_.error(cur().span, "expected '}' to close RESOURCE body",
                        "add '}' before this line");
            break;
        }
        if (check(TokenKind::IDENTIFIER)) {
            decl->fields.push_back(parse_resource_field());
        } else {
            diag_.error(cur().span,
                        std::format("expected field name, found '{}'",
                                    cur().value.empty() ? std::string(cur().kind_name())
                                                        : cur().value));
            advance();
        }
    }
    const Token& rb = expect(TokenKind::RBRACE);
    decl->span = {start, rb.span.end};
    return decl;
}

// ===========================================================================
// API (EndpointDecl)
// ===========================================================================

bool Parser::parse_endpoint_body(EndpointDecl& decl) {
    TraceScope trace_scope(*this, "parse_endpoint_body");
    if (match(TokenKind::LBRACE)) {
        while (!check(TokenKind::RBRACE) && !at_end()) {
            // Recovery: missing closing brace
            if (is_statement_start(cur().kind)) {
                diag_.error(cur().span, "expected '}' to close API body",
                            "add '}' before this line");
                break;
            }
            if (check(TokenKind::REQUIRE)) {
                advance();
                if (!check(TokenKind::AUTHENTICATION)) {
                    diag_.expected(TokenKind::AUTHENTICATION, cur());
                } else {
                    advance();
                }
                decl.require_auth = true;
            } else if (check(TokenKind::RATE_LIMIT)) {
                advance();
                const Token& num = expect(TokenKind::NUMBER_LITERAL);
                double rate = 0.0;
                try { rate = std::stod(num.value); } catch (...) {}
                expect(TokenKind::PER);
                if (!is_time_unit(cur().kind)) {
                    diag_.error(cur().span,
                                std::format("expected time unit (SECOND/MINUTE/HOUR/DAY), found '{}'",
                                            cur().value.empty() ? std::string(cur().kind_name())
                                                                : cur().value));
                } else {
                    EndpointDecl::RateLimit rl;
                    rl.rate = rate;
                    rl.unit = std::string(cur().kind_name());
                    rl.span = {num.span.start, cur().span.end};
                    decl.rate_limit = std::move(rl);
                    advance();
                }
            } else if (check(TokenKind::DESCRIPTION)) {
                advance();
                const Token& str = expect(TokenKind::STRING_LITERAL);
                decl.description = str.value;
            } else {
                diag_.error(cur().span,
                            std::format("unexpected token '{}' in API body",
                                        cur().value.empty() ? std::string(cur().kind_name())
                                                            : cur().value));
                advance();
            }
        }
        expect(TokenKind::RBRACE);
        return true;
    }

    // Support unbraced properties directly following API /path
    while (check(TokenKind::REQUIRE) || check(TokenKind::RATE_LIMIT) || check(TokenKind::DESCRIPTION)) {
        if (check(TokenKind::REQUIRE)) {
            advance();
            if (!check(TokenKind::AUTHENTICATION)) {
                diag_.expected(TokenKind::AUTHENTICATION, cur());
            } else {
                advance();
            }
            decl.require_auth = true;
        } else if (check(TokenKind::RATE_LIMIT)) {
            advance();
            const Token& num = expect(TokenKind::NUMBER_LITERAL);
            double rate = 0.0;
            try { rate = std::stod(num.value); } catch (...) {}
            expect(TokenKind::PER);
            if (!is_time_unit(cur().kind)) {
                diag_.error(cur().span, "expected time unit (SECOND/MINUTE/HOUR/DAY)");
            } else {
                EndpointDecl::RateLimit rl;
                rl.rate = rate;
                rl.unit = std::string(cur().kind_name());
                rl.span = {num.span.start, cur().span.end};
                decl.rate_limit = std::move(rl);
                advance();
            }
        } else if (check(TokenKind::DESCRIPTION)) {
            advance();
            const Token& str = expect(TokenKind::STRING_LITERAL);
            decl.description = str.value;
        }
    }
    return true;
}

std::unique_ptr<EndpointDecl> Parser::parse_endpoint() {
    TraceScope trace_scope(*this, "parse_endpoint");
    SourceLocation start = cur().span.start;
    expect(TokenKind::API);
    RoutePattern route = parse_route();
    last_endpoint_route_ = route;

    auto decl = std::make_unique<EndpointDecl>(std::move(route), SourceSpan{start, cur().span.start});
    parse_endpoint_body(*decl);
    decl->span.end = cur().span.start;
    return decl;
}

// ===========================================================================
// Route pattern
// ===========================================================================

RoutePattern Parser::parse_route() {
    TraceScope trace_scope(*this, "parse_route");
    RoutePattern route;
    route.span.start = cur().span.start;

    // A route must start with '/'
    if (!check(TokenKind::SLASH)) {
        diag_.expected("route pattern starting with '/'", cur());
        route.span.end = cur().span.start;
        return route;
    }

    while (check(TokenKind::SLASH)) {
        advance();  // consume '/'

        PathSegment seg;
        seg.span.start = cur().span.start;

        if (check(TokenKind::STAR)) {
            // Wildcard segment *
            seg.kind = PathSegment::Kind::Wildcard;
            seg.span = cur().span;
            advance();
        } else if (check(TokenKind::COLON)) {
            // Path parameter  :id
            seg.kind = PathSegment::Kind::Param;
            advance();  // consume ':'
            const Token& id = expect(TokenKind::IDENTIFIER);
            seg.name = id.value;
            seg.span = {seg.span.start, id.span.end};
        } else if (check(TokenKind::IDENTIFIER)) {
            // Static segment, but could be a keyword used as path component
            seg.kind = PathSegment::Kind::Static;
            seg.name = cur().value;
            seg.span = cur().span;
            advance();
        } else if (is_keyword(cur().kind)) {
            // Keywords used as path static segments (e.g., /api, /users)
            seg.kind = PathSegment::Kind::Static;
            seg.name = cur().value;
            seg.span = cur().span;
            advance();
        } else if (check(TokenKind::NUMBER_LITERAL)) {
            // Numeric static segments (e.g., /documents/123)
            seg.kind = PathSegment::Kind::Static;
            seg.name = cur().value;
            seg.span = cur().span;
            advance();
        } else {
            // End of route
            break;
        }
        route.segments.push_back(std::move(seg));

        // Check if there's another slash segment
        if (!check(TokenKind::SLASH)) break;
    }

    route.span.end = cur().span.start;
    return route;
}

// ===========================================================================
// ALLOW / DENY rule  or  FIELD permission
// ===========================================================================

std::unique_ptr<ASTNode> Parser::parse_rule_or_field_perm() {
    TraceScope trace_scope(*this, "parse_rule_or_field_perm");
    SourceLocation start = cur().span.start;
    RuleAction action = check(TokenKind::ALLOW) ? RuleAction::ALLOW : RuleAction::DENY;
    advance();  // consume ALLOW/DENY

    if (check(TokenKind::FIELD)) {
        return parse_field_permission(action, start);
    }
    return parse_rule(action, start);
}

std::unique_ptr<RuleStmt> Parser::parse_rule(RuleAction action, SourceLocation start) {
    TraceScope trace_scope(*this, "parse_rule");
    // The ALLOW/DENY was already consumed by the caller.
    // cur() is now the HTTP method or '*'.

    SourceSpan method_span = cur().span;
    HttpMethod method;
    if (check(TokenKind::STAR)) {
        method = HttpMethod::ALL;
        advance();
    } else if (is_http_method(cur().kind)) {
        method = token_to_http_method(cur().kind);
        advance();
    } else {
        diag_.error(cur().span, "expected HTTP method (GET POST PUT PATCH DELETE HEAD OPTIONS or *)");
        synchronize();
        return nullptr;
    }
    method_span.end = cur().span.start;

    RoutePattern route;
    if (check(TokenKind::SLASH)) {
        route = parse_route();
    } else if (last_endpoint_route_.has_value()) {
        route = *last_endpoint_route_;
    } else {
        diag_.expected("route pattern starting with '/'", cur());
        synchronize();
        return nullptr;
    }

    // Ensure we have ROLE
    if (!check(TokenKind::ROLE)) {
        diag_.expected("ROLE keyword", cur());
        synchronize();
        return nullptr;
    }
    advance();  // consume ROLE

    auto stmt = std::make_unique<RuleStmt>(
        action, method, method_span, std::move(route),
        SourceSpan{start, cur().span.start});

    // role-list
    std::vector<SourceSpan> role_spans;
    stmt->roles      = parse_identifier_list(&role_spans);
    stmt->role_spans = std::move(role_spans);

    // Optional IF clause
    if (match(TokenKind::IF)) {
        DepthGuard dg(depth_);
        if (!dg.ok) {
            diag_.error(cur().span, "expression nesting depth exceeded");
        } else {
            stmt->condition = parse_expr();
        }
    }

    stmt->span.end = cur().span.start;
    return stmt;
}

std::unique_ptr<FieldPermissionStmt> Parser::parse_field_permission(RuleAction action, SourceLocation start) {
    TraceScope trace_scope(*this, "parse_field_permission");
    expect(TokenKind::FIELD);

    auto stmt = std::make_unique<FieldPermissionStmt>(action, SourceSpan{start, cur().span.start});
    stmt->fields = parse_field_list();

    if (match(TokenKind::ON)) {
        stmt->route = parse_route();
    } else if (last_endpoint_route_.has_value()) {
        stmt->route = *last_endpoint_route_;
    } else {
        diag_.expected("ON <route>", cur());
    }

    expect(TokenKind::FOR);
    expect(TokenKind::ROLE);

    std::vector<SourceSpan> role_spans;
    stmt->roles      = parse_identifier_list(&role_spans);
    stmt->role_spans = std::move(role_spans);

    stmt->span.end = cur().span.start;
    return stmt;
}

// ===========================================================================
// OWNER
// ===========================================================================

std::unique_ptr<OwnershipRule> Parser::parse_ownership() {
    TraceScope trace_scope(*this, "parse_ownership");
    SourceLocation start = cur().span.start;
    expect(TokenKind::OWNER);
    const Token& owner_tok = expect(TokenKind::IDENTIFIER);

    auto rule = std::make_unique<OwnershipRule>(
        owner_tok.value, SourceSpan{start, cur().span.start});

    expect(TokenKind::CAN);

    // action-list: identifier { ',' identifier }
    rule->actions = parse_identifier_list();

    expect(TokenKind::ON);

    const Token& res_tok = expect(TokenKind::IDENTIFIER);
    rule->resource      = res_tok.value;
    rule->resource_span = res_tok.span;

    rule->span.end = res_tok.span.end;
    return rule;
}

// ===========================================================================
// INVARIANT
// ===========================================================================

std::unique_ptr<InvariantDecl> Parser::parse_invariant() {
    TraceScope trace_scope(*this, "parse_invariant");
    SourceLocation start = cur().span.start;
    expect(TokenKind::INVARIANT);
    const Token& name_tok = expect(TokenKind::IDENTIFIER);
    SourceSpan name_span  = name_tok.span;

    expect(TokenKind::LBRACE);
    DepthGuard dg(depth_);
    ExprPtr cond;
    if (!dg.ok) {
        diag_.error(cur().span, "expression nesting depth exceeded");
    } else {
        cond = parse_expr();
    }
    const Token& rb = expect(TokenKind::RBRACE);

    auto decl = std::make_unique<InvariantDecl>(
        name_tok.value, name_span, SourceSpan{start, rb.span.end});
    decl->condition = std::move(cond);
    return decl;
}

// ===========================================================================
// TEST
// ===========================================================================

TestCase Parser::parse_test_case() {
    TraceScope trace_scope(*this, "parse_test_case");
    TestCase tc;
    tc.span.start = cur().span.start;
    expect(TokenKind::REQUEST);

    // HTTP method
    if (check(TokenKind::STAR)) {
        tc.method = HttpMethod::ALL;
        advance();
    } else if (is_http_method(cur().kind)) {
        tc.method = token_to_http_method(cur().kind);
        advance();
    } else {
        diag_.error(cur().span, "expected HTTP method in test case");
        tc.method = HttpMethod::GET;
    }

    tc.route = parse_route();

    // Optional AS identifier
    if (match(TokenKind::AS)) {
        const Token& role_tok = expect(TokenKind::IDENTIFIER);
        tc.as_role = role_tok.value;
        tc.as_span = role_tok.span;
    }

    // Optional WITH { field: literal, … }
    if (match(TokenKind::WITH)) {
        expect(TokenKind::LBRACE);
        while (!check(TokenKind::RBRACE) && !at_end()) {
            const Token& key_tok = expect(TokenKind::IDENTIFIER);
            expect(TokenKind::COLON);
            ExprPtr val = parse_primary_expr();
            if (val) {
                TestCase::WithData wd;
                wd.key   = key_tok.value;
                wd.value = std::move(val);
                tc.with_data.push_back(std::move(wd));
            }
            if (!match(TokenKind::COMMA)) break;
        }
        expect(TokenKind::RBRACE);
    }

    expect(TokenKind::EXPECT);
    if (check(TokenKind::ALLOW)) {
        tc.expect_kind = TestCase::ExpectKind::Allow;
        advance();
    } else if (check(TokenKind::DENY)) {
        tc.expect_kind = TestCase::ExpectKind::Deny;
        advance();
    } else if (check(TokenKind::STATUS)) {
        tc.expect_kind = TestCase::ExpectKind::Status;
        advance();
        const Token& num = expect(TokenKind::NUMBER_LITERAL);
        tc.expect_status = num.value;
    } else {
        diag_.error(cur().span, "expected ALLOW, DENY, or STATUS <number> after EXPECT");
        tc.expect_kind = TestCase::ExpectKind::Deny;
    }

    tc.span.end = cur().span.start;
    return tc;
}

std::unique_ptr<TestDecl> Parser::parse_test() {
    TraceScope trace_scope(*this, "parse_test");
    SourceLocation start = cur().span.start;
    expect(TokenKind::TEST);
    const Token& desc_tok = expect(TokenKind::STRING_LITERAL);

    auto decl = std::make_unique<TestDecl>(desc_tok.value, SourceSpan{start, cur().span.start});

    expect(TokenKind::LBRACE);
    while (!check(TokenKind::RBRACE) && !at_end()) {
        // Recovery: missing closing brace
        if (is_statement_start(cur().kind)) {
            diag_.error(cur().span, "expected '}' to close TEST body",
                        "add '}' before this line");
            break;
        }
        if (check(TokenKind::REQUEST)) {
            decl->cases.push_back(parse_test_case());
        } else {
            diag_.error(cur().span, "expected REQUEST in test block");
            advance();
        }
    }
    const Token& rb = expect(TokenKind::RBRACE);
    decl->span.end  = rb.span.end;
    return decl;
}

// ===========================================================================
// Identifier list helpers
// ===========================================================================

std::vector<std::string> Parser::parse_identifier_list(std::vector<SourceSpan>* spans) {
    TraceScope trace_scope(*this, "parse_identifier_list");
    std::vector<std::string> ids;
    if (!check(TokenKind::IDENTIFIER)) {
        diag_.expected(TokenKind::IDENTIFIER, cur());
        return ids;
    }
    do {
        const Token& id = expect(TokenKind::IDENTIFIER);
        ids.push_back(id.value);
        if (spans) spans->push_back(id.span);
    } while (match(TokenKind::COMMA) && check(TokenKind::IDENTIFIER));
    return ids;
}

std::vector<FieldAccess> Parser::parse_field_list() {
    TraceScope trace_scope(*this, "parse_field_list");
    std::vector<FieldAccess> fields;
    do {
        fields.push_back(parse_field_access());
    } while (match(TokenKind::COMMA) && check(TokenKind::IDENTIFIER));
    return fields;
}

FieldAccess Parser::parse_field_access() {
    TraceScope trace_scope(*this, "parse_field_access");
    FieldAccess fa;
    const Token& first = expect(TokenKind::IDENTIFIER);
    fa.span.start = first.span.start;

    if (check(TokenKind::DOT)) {
        advance();
        const Token& second = expect(TokenKind::IDENTIFIER);
        fa.resource = first.value;
        fa.field    = second.value;
        fa.span.end = second.span.end;
    } else {
        fa.field    = first.value;
        fa.span.end = first.span.end;
    }
    return fa;
}

HttpMethod Parser::parse_http_method() {
    TraceScope trace_scope(*this, "parse_http_method");
    if (check(TokenKind::STAR)) { advance(); return HttpMethod::ALL; }
    if (!is_http_method(cur().kind)) {
        diag_.error(cur().span, "expected an HTTP method");
        return HttpMethod::GET;
    }
    auto m = token_to_http_method(cur().kind);
    advance();
    return m;
}

// ===========================================================================
// Expressions  (Pratt / recursive-descent hybrid)
// ===========================================================================
// Precedence (lowest → highest):
//   5: OR
//   4: AND
//   3: == != < <= > >=
//   2: NOT (prefix unary)
//   1: primary (literals, attribute access, function call, parens)

ExprPtr Parser::parse_expr() {
    TraceScope trace_scope(*this, "parse_expr");
    DepthGuard dg(depth_);
    if (!dg.ok) {
        diag_.error(cur().span, "expression nesting too deep");
        return nullptr;
    }
    return parse_or_expr();
}

ExprPtr Parser::parse_or_expr() {
    TraceScope trace_scope(*this, "parse_or_expr");
    SourceLocation start = cur().span.start;
    ExprPtr lhs = parse_and_expr();
    if (!lhs) return nullptr;

    while (check(TokenKind::OR)) {
        SourceSpan op_span = cur().span;
        advance();
        ExprPtr rhs = parse_and_expr();
        if (!rhs) break;
        SourceSpan span{start, rhs->span.end};
        lhs = std::make_unique<BinaryExpr>(
            TokenKind::OR, std::move(lhs), std::move(rhs), op_span, span);
    }
    return lhs;
}

ExprPtr Parser::parse_and_expr() {
    TraceScope trace_scope(*this, "parse_and_expr");
    SourceLocation start = cur().span.start;
    ExprPtr lhs = parse_compare_expr();
    if (!lhs) return nullptr;

    while (check(TokenKind::AND)) {
        SourceSpan op_span = cur().span;
        advance();
        ExprPtr rhs = parse_compare_expr();
        if (!rhs) break;
        SourceSpan span{start, rhs->span.end};
        lhs = std::make_unique<BinaryExpr>(
            TokenKind::AND, std::move(lhs), std::move(rhs), op_span, span);
    }
    return lhs;
}

ExprPtr Parser::parse_compare_expr() {
    TraceScope trace_scope(*this, "parse_compare_expr");
    SourceLocation start = cur().span.start;
    ExprPtr lhs = parse_unary_expr();
    if (!lhs) return nullptr;

    if (is_comparison_op(cur().kind)) {
        TokenKind  op      = cur().kind;
        SourceSpan op_span = cur().span;
        advance();
        ExprPtr rhs = parse_unary_expr();
        if (!rhs) return lhs;
        SourceSpan span{start, rhs->span.end};
        return std::make_unique<BinaryExpr>(
            op, std::move(lhs), std::move(rhs), op_span, span);
    }
    return lhs;
}

ExprPtr Parser::parse_unary_expr() {
    TraceScope trace_scope(*this, "parse_unary_expr");
    if (check(TokenKind::NOT)) {
        SourceLocation start = cur().span.start;
        advance();
        DepthGuard dg(depth_);
        if (!dg.ok) {
            diag_.error(cur().span, "NOT nesting too deep");
            return nullptr;
        }
        ExprPtr operand = parse_primary_expr();
        if (!operand) return nullptr;
        SourceSpan span{start, operand->span.end};
        return std::make_unique<UnaryExpr>(std::move(operand), span);
    }
    return parse_primary_expr();
}

ExprPtr Parser::parse_primary_expr() {
    TraceScope trace_scope(*this, "parse_primary_expr");
    DepthGuard dg(depth_);
    if (!dg.ok) {
        diag_.error(cur().span, "expression too deeply nested");
        return nullptr;
    }

    SourceLocation start = cur().span.start;

    // Grouped expression
    if (check(TokenKind::LPAREN)) {
        advance();
        ExprPtr inner = parse_expr();
        const Token& rp = expect(TokenKind::RPAREN);
        if (!inner) return nullptr;
        SourceSpan span{start, rp.span.end};
        return std::make_unique<GroupExpr>(std::move(inner), span);
    }

    // String literal
    if (check(TokenKind::STRING_LITERAL)) {
        auto v = cur().value;
        SourceSpan sp = cur().span;
        advance();
        return std::make_unique<LiteralExpr>(LiteralExpr::Kind::String, std::move(v), sp);
    }

    // Number literal
    if (check(TokenKind::NUMBER_LITERAL)) {
        auto v = cur().value;
        SourceSpan sp = cur().span;
        advance();
        return std::make_unique<LiteralExpr>(LiteralExpr::Kind::Number, std::move(v), sp);
    }

    // Boolean literals
    if (check(TokenKind::TRUE_KW)) {
        SourceSpan sp = cur().span;
        advance();
        return std::make_unique<LiteralExpr>(LiteralExpr::Kind::Boolean, "true", sp);
    }
    if (check(TokenKind::FALSE_KW)) {
        SourceSpan sp = cur().span;
        advance();
        return std::make_unique<LiteralExpr>(LiteralExpr::Kind::Boolean, "false", sp);
    }

    // NULL literal
    if (check(TokenKind::NULL_KW)) {
        SourceSpan sp = cur().span;
        advance();
        return std::make_unique<LiteralExpr>(LiteralExpr::Kind::Null, "", sp);
    }

    // Identifier → attribute access or function call
    if (check(TokenKind::IDENTIFIER)) {
        std::vector<std::string> parts;
        std::vector<SourceSpan>  part_spans;

        do {
            const Token& id = advance();
            parts.push_back(id.value);
            part_spans.push_back(id.span);
        } while (match(TokenKind::DOT) && check(TokenKind::IDENTIFIER));

        // If followed by '(' it's a function or method call
        if (check(TokenKind::LPAREN)) {
            advance();  // consume '('
            std::string name;
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (i) name += '.';
                name += parts[i];
            }
            SourceSpan name_sp{part_spans.front().start, part_spans.back().end};
            std::vector<ExprPtr> args;

            if (!check(TokenKind::RPAREN)) {
                do {
                    ExprPtr arg = parse_expr();
                    if (!arg) break;
                    args.push_back(std::move(arg));
                } while (match(TokenKind::COMMA));
            }
            const Token& rp = expect(TokenKind::RPAREN);
            SourceSpan span{start, rp.span.end};
            return std::make_unique<FunctionCallExpr>(
                std::move(name), name_sp, std::move(args), span);
        }

        // Attribute access
        SourceSpan span{start, part_spans.back().end};
        return std::make_unique<AttributeExpr>(
            std::move(parts), std::move(part_spans), span);
    }

    // Nothing matched
    if (!at_end()) {
        diag_.error(cur().span,
                    std::format("expected an expression, found '{}'",
                                cur().value.empty() ? std::string(cur().kind_name())
                                                    : cur().value));
        advance();  // eat the bad token to avoid infinite loops
    }
    return nullptr;
}

} // namespace safeapi
