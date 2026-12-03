#pragma once
// safeapi/parser.hpp – Recursive-descent parser for SafeAPI.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "ast.hpp"
#include "diagnostic.hpp"
#include "token.hpp"

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace safeapi {

// ===========================================================================
// Parser
// ===========================================================================

/// Recursive-descent parser.  Produces a Program AST or recovers gracefully.
///
/// Error-recovery strategy
/// =======================
/// * When a parse rule fails, the parser calls `synchronize()` which advances
///   to the next statement-level token (ALLOW, DENY, API, ROLE, …) so that
///   subsequent statements can still be parsed.
/// * Recursion depth is capped at kMaxDepth to survive hostile input.
/// * The parser never throws; all errors go through DiagnosticEngine.
class Parser {
public:
    static constexpr int kMaxDepth = 128;

    explicit Parser(std::vector<Token> tokens, DiagnosticEngine& diag);

    /// Parse all statements and return the program.  May be partial on error.
    Program parse();

    struct TraceEvent {
        std::string action, rule, token, value;
        std::size_t position;
        uint32_t line, column;
        int depth;
    };
    void enable_trace() { trace_enabled_ = true; }
    const std::vector<TraceEvent>& trace() const { return trace_; }
    bool trace_truncated() const { return trace_truncated_; }

private:
    bool trace_enabled_ = false, trace_truncated_ = false;
    std::vector<TraceEvent> trace_;
    std::vector<std::string> trace_stack_;
    void record_trace(const std::string& action);
    struct TraceScope {
        Parser& parser;
        TraceScope(Parser& p, const char* rule) : parser(p) {
            if (parser.trace_enabled_) { parser.trace_stack_.push_back(rule); parser.record_trace("Enter"); }
        }
        ~TraceScope() {
            if (parser.trace_enabled_) { parser.record_trace("Return"); parser.trace_stack_.pop_back(); }
        }
    };
    std::vector<Token> tokens_;
    DiagnosticEngine&  diag_;
    std::size_t        pos_   = 0;
    int                depth_ = 0;
    std::optional<RoutePattern> last_endpoint_route_;

    // -----------------------------------------------------------------------
    // Token navigation
    // -----------------------------------------------------------------------

    const Token& cur()  const;
    const Token& peek(std::size_t n = 1) const;

    bool at_end() const;
    bool check(TokenKind k)  const { return cur().kind == k; }

    /// Advance and return the consumed token.
    const Token& advance();

    /// If cur() matches k, advance and return true.
    bool match(TokenKind k);

    /// If cur() matches any of the given kinds, advance and return true.
    template <typename... Ks>
    bool match_any(Ks... ks);

    /// Consume the current token if it matches k, else emit diagnostic and
    /// return a synthetic token (error recovery—does NOT throw).
    const Token& expect(TokenKind k);

    /// Consume the current token if it matches k, else return nullopt
    /// without emitting a diagnostic.
    std::optional<std::reference_wrapper<const Token>> try_consume(TokenKind k);

    // -----------------------------------------------------------------------
    // Error recovery
    // -----------------------------------------------------------------------

    /// Advance past tokens until we reach a statement-level keyword or EOF.
    void synchronize();

    // -----------------------------------------------------------------------
    // Recursion guard (returns false when depth exceeded)
    // -----------------------------------------------------------------------

    struct DepthGuard {
        int& depth;
        bool ok;
        explicit DepthGuard(int& d) : depth(d), ok(++d < kMaxDepth) {}
        ~DepthGuard() { --depth; }
    };

    // -----------------------------------------------------------------------
    // Statement parsers
    // -----------------------------------------------------------------------

    std::unique_ptr<ASTNode> parse_statement();
    std::unique_ptr<VersionDecl>         parse_version();
    std::unique_ptr<ImportDecl>          parse_import();
    std::unique_ptr<PolicyDecl>          parse_policy();
    std::unique_ptr<RoleDecl>            parse_role();
    std::unique_ptr<ResourceDecl>        parse_resource();
    std::unique_ptr<EndpointDecl>        parse_endpoint();
    std::unique_ptr<ASTNode>             parse_rule_or_field_perm();
    std::unique_ptr<RuleStmt>            parse_rule(RuleAction action, SourceLocation start);
    std::unique_ptr<FieldPermissionStmt> parse_field_permission(RuleAction action, SourceLocation start);
    std::unique_ptr<OwnershipRule>       parse_ownership();
    std::unique_ptr<InvariantDecl>       parse_invariant();
    std::unique_ptr<TestDecl>            parse_test();

    // Sub-parsers
    RoutePattern             parse_route();
    ResourceField            parse_resource_field();
    TestCase                 parse_test_case();
    std::vector<std::string> parse_identifier_list(std::vector<SourceSpan>* spans = nullptr);
    std::vector<FieldAccess> parse_field_list();
    FieldAccess              parse_field_access();
    HttpMethod               parse_http_method();

    // Endpoint properties
    bool parse_endpoint_body(EndpointDecl& decl);

    // -----------------------------------------------------------------------
    // Expression parsers (Pratt / recursive descent)
    // -----------------------------------------------------------------------

    ExprPtr parse_expr();
    ExprPtr parse_or_expr();
    ExprPtr parse_and_expr();
    ExprPtr parse_compare_expr();
    ExprPtr parse_unary_expr();
    ExprPtr parse_primary_expr();

    // -----------------------------------------------------------------------
    // Helpers
    // -----------------------------------------------------------------------

    static bool is_statement_start(TokenKind k);
    SourceSpan  span_for(const Token& t) const { return t.span; }
};

} // namespace safeapi
