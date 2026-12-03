#pragma once
// safeapi/token.hpp – Complete token definitions for the SafeAPI language.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "source_file.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace safeapi {

// ===========================================================================
// Token kinds
// ===========================================================================
// Ordering rule: keywords first (sorted alphabetically for readability), then
// literals, operators, punctuation and specials.  The is_keyword() helper
// relies on the range [ALLOW .. WITH] being contiguous.

enum class TokenKind : uint8_t {
    // -----------------------------------------------------------------------
    // Keywords (case-sensitive, see LANGUAGE_SPEC §2.2)
    // -----------------------------------------------------------------------
    ALLOW = 0,
    AND,
    API,
    AS,
    AUTHENTICATION,
    BOOLEAN,      // type keyword
    CAN,
    DATE,         // type keyword
    DAY,
    DELETE,
    DENY,
    DESCRIPTION,
    EXPECT,
    EXTENDS,
    FALSE_KW,     // boolean literal keyword
    FIELD,
    FOR,
    GET,
    HEAD,
    HOUR,
    IF,
    IMPORT,
    INVARIANT,
    MINUTE,
    NOT,
    NULL_KW,      // null literal keyword
    NUMBER,       // type keyword
    OBJECT,       // type keyword
    ON,
    OPTIONS,
    OR,
    OWNER,
    PATCH,
    PER,
    PERMISSIONS,
    POLICY,
    POST,
    PUT,
    RATE_LIMIT,
    REQUEST,
    REQUIRE,
    RESOURCE,
    ROLE,
    SECOND,
    STATUS,
    STRING,       // type keyword
    TEST,
    TRUE_KW,      // boolean literal keyword
    VERSION,
    WITH,
    // -----------------------------------------------------------------------
    // Identifiers (not keywords)
    // -----------------------------------------------------------------------
    IDENTIFIER,
    // -----------------------------------------------------------------------
    // Literals
    // -----------------------------------------------------------------------
    STRING_LITERAL,   // "..." (value = interpreted content, i.e. escapes resolved)
    NUMBER_LITERAL,   // digits, optional fraction
    // -----------------------------------------------------------------------
    // Operators
    // -----------------------------------------------------------------------
    EQUAL_EQUAL,      // ==
    NOT_EQUAL,        // !=
    LESS,             // <
    LESS_EQUAL,       // <=
    GREATER,          // >
    GREATER_EQUAL,    // >=
    // -----------------------------------------------------------------------
    // Punctuation
    // -----------------------------------------------------------------------
    LPAREN,           // (
    RPAREN,           // )
    LBRACE,           // {
    RBRACE,           // }
    COMMA,            // ,
    DOT,              // .
    COLON,            // :
    SEMICOLON,        // ;
    STAR,             // *
    SLASH,            // /  (only when it introduces a path)
    // -----------------------------------------------------------------------
    // Path-related
    // -----------------------------------------------------------------------
    PATH_SEP,         // / inside a route pattern
    COLON_PARAM,      // : before a path parameter name (:/id)
    // -----------------------------------------------------------------------
    // Special
    // -----------------------------------------------------------------------
    END_OF_FILE,
    ERROR             // Produced on unrecognised input; value = offending text.
};

// ---------------------------------------------------------------------------
// Convenience predicates (fast – no branching over all kinds)
// ---------------------------------------------------------------------------
constexpr bool is_keyword(TokenKind k) {
    return k >= TokenKind::ALLOW && k <= TokenKind::WITH;
}

constexpr bool is_http_method(TokenKind k) {
    return k == TokenKind::GET   || k == TokenKind::POST   ||
           k == TokenKind::PUT   || k == TokenKind::PATCH  ||
           k == TokenKind::DELETE|| k == TokenKind::HEAD   ||
           k == TokenKind::OPTIONS;
}

constexpr bool is_type_keyword(TokenKind k) {
    return k == TokenKind::STRING  || k == TokenKind::NUMBER  ||
           k == TokenKind::BOOLEAN || k == TokenKind::DATE    ||
           k == TokenKind::OBJECT;
}

constexpr bool is_comparison_op(TokenKind k) {
    return k >= TokenKind::EQUAL_EQUAL && k <= TokenKind::GREATER_EQUAL;
}

constexpr bool is_literal(TokenKind k) {
    return k == TokenKind::STRING_LITERAL || k == TokenKind::NUMBER_LITERAL ||
           k == TokenKind::TRUE_KW        || k == TokenKind::FALSE_KW       ||
           k == TokenKind::NULL_KW;
}

constexpr bool is_time_unit(TokenKind k) {
    return k == TokenKind::SECOND || k == TokenKind::MINUTE ||
           k == TokenKind::HOUR   || k == TokenKind::DAY;
}

// ---------------------------------------------------------------------------
// Human-readable name (for diagnostics)
// ---------------------------------------------------------------------------
std::string_view token_kind_name(TokenKind k);

// Map an identifier string to its keyword kind (returns IDENTIFIER if not one).
TokenKind keyword_kind(std::string_view text);

// ===========================================================================
// Token
// ===========================================================================

struct Token {
    TokenKind  kind  = TokenKind::ERROR;
    std::string value;        ///< Lexeme text (or interpreted string content)
    SourceSpan  span;

    Token() = default;
    Token(TokenKind k, std::string v, SourceSpan s)
        : kind(k), value(std::move(v)), span(s) {}

    bool is(TokenKind k)     const { return kind == k; }
    bool is_not(TokenKind k) const { return kind != k; }

    /// Convenience: is the token any one of the given kinds?
    template <typename... Ks>
    bool is_any(Ks... ks) const { return ((kind == ks) || ...); }

    std::string_view kind_name() const { return token_kind_name(kind); }
};

} // namespace safeapi
