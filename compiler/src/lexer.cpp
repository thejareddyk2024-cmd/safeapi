// safeapi/lexer.cpp – Hand-written C++20 lexer implementation.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "lexer.hpp"

#include <cassert>
#include <cctype>
#include <format>
#include <string>

namespace safeapi {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

Lexer::Lexer(const SourceFile& source, DiagnosticEngine& diag)
    : source_(source), diag_(diag), text_(source.text()) {}

// ---------------------------------------------------------------------------
// tokenize()
// ---------------------------------------------------------------------------

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    tokens.reserve(256);

    while (true) {
        skip_whitespace_and_comments();
        if (at_end()) break;

        SourceLocation start = here();
        char ch = cur();

        Token tok = [&]() -> Token {
            // Identifier / keyword
            if (std::isalpha(static_cast<unsigned char>(ch)) || ch == '_') {
                return scan_word(start);
            }
            // Digit → number literal
            if (std::isdigit(static_cast<unsigned char>(ch))) {
                return scan_number(start);
            }
            // Negative number literal: '-' immediately followed by a digit
            if (ch == '-' && std::isdigit(static_cast<unsigned char>(peek()))) {
                return scan_number(start);
            }
            // String literal
            if (ch == '"') {
                return scan_string(start);
            }
            // Slash: could be /, //, or /*
            if (ch == '/') {
                return scan_slash(start);
            }
            // Single-character punctuation
            switch (ch) {
                case '(': advance(); return make(TokenKind::LPAREN,    start);
                case ')': advance(); return make(TokenKind::RPAREN,    start);
                case '{': advance(); return make(TokenKind::LBRACE,    start);
                case '}': advance(); return make(TokenKind::RBRACE,    start);
                case ',': advance(); return make(TokenKind::COMMA,     start);
                case '.': advance(); return make(TokenKind::DOT,       start);
                case ':': advance(); return make(TokenKind::COLON,     start);
                case ';': advance(); return make(TokenKind::SEMICOLON, start);
                case '*': advance(); return make(TokenKind::STAR,      start);
                default:  return scan_operator(start);
            }
        }();

        tokens.push_back(std::move(tok));
    }

    tokens.push_back(make(TokenKind::END_OF_FILE, here()));
    return tokens;
}

// ---------------------------------------------------------------------------
// Low-level character helpers
// ---------------------------------------------------------------------------

char Lexer::cur() const {
    return at_end() ? '\0' : text_[pos_];
}

char Lexer::peek(int n) const {
    auto idx = static_cast<std::size_t>(static_cast<int>(pos_) + n);
    return idx < text_.size() ? text_[idx] : '\0';
}

char Lexer::advance() {
    if (at_end()) return '\0';
    char ch = text_[pos_++];
    if (ch == '\n') { ++line_; col_ = 1; }
    else            { ++col_; }
    return ch;
}

template <typename Pred>
int Lexer::advance_while(Pred pred) {
    int count = 0;
    while (!at_end() && pred(cur())) { advance(); ++count; }
    return count;
}

// ---------------------------------------------------------------------------
// Whitespace / comment skipping
// ---------------------------------------------------------------------------

void Lexer::skip_whitespace_and_comments() {
    while (!at_end()) {
        char ch = cur();
        if (std::isspace(static_cast<unsigned char>(ch))) {
            advance();
        } else if (ch == '/' && peek() == '/') {
            advance(); advance();   // consume "//"
            skip_line_comment();
        } else if (ch == '/' && peek() == '*') {
            // Distinguish block comments /* ... */ from wildcard path segments /.../*
            // If preceding char was a word/identifier/colon char, this '/' is a path separator
            bool in_path = (pos_ > 0 && (std::isalnum(static_cast<unsigned char>(text_[pos_ - 1])) ||
                                         text_[pos_ - 1] == '_' || text_[pos_ - 1] == ':'));
            if (!in_path) {
                advance(); advance();   // consume "/*"
                skip_block_comment();
            } else {
                break;
            }
        } else {
            break;
        }
    }
}

void Lexer::skip_line_comment() {
    while (!at_end() && cur() != '\n') advance();
}

void Lexer::skip_block_comment() {
    // Block comments do not nest (LANGUAGE_SPEC §2.6).
    SourceLocation open_loc = here();
    while (!at_end()) {
        if (cur() == '*' && peek() == '/') {
            advance(); advance();   // consume "*/"
            return;
        }
        advance();
    }
    // Unterminated block comment
    diag_.error(SourceSpan(open_loc, here()),
                "unterminated block comment",
                "add '*/' to close this block comment");
}

// ---------------------------------------------------------------------------
// Scanners
// ---------------------------------------------------------------------------

Token Lexer::scan_word(SourceLocation start) {
    std::string text;
    // Identifiers: letter { letter | digit | '_' | '-' }
    while (!at_end()) {
        char ch = cur();
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' ||
            (ch == '-' && (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_'))) {
            text += advance();
        } else {
            break;
        }
    }
    TokenKind k = keyword_kind(text);
    return make(k, std::move(text), start);
}

Token Lexer::scan_string(SourceLocation start) {
    advance();  // consume opening '"'
    std::string value;
    bool closed = false;

    while (!at_end()) {
        char ch = cur();
        if (ch == '"') {
            advance();  // consume closing '"'
            closed = true;
            break;
        }
        if (ch == '\n') {
            // Unescaped newline in string → error, do not consume newline so
            // the line counter stays correct.
            break;
        }
        if (ch == '\\') {
            advance();  // consume backslash
            char esc = cur();
            switch (esc) {
                case '"':  value += '"';  break;
                case '\\': value += '\\'; break;
                case 'n':  value += '\n'; break;
                case 'r':  value += '\r'; break;
                case 't':  value += '\t'; break;
                default:
                    diag_.error(span_from(start),
                                std::format("unknown escape sequence '\\{}'", esc),
                                "valid escapes: \\\" \\\\ \\n \\r \\t");
                    value += esc;
                    break;
            }
            if (esc != '\0' && !at_end()) advance();
        } else {
            value += advance();
        }
    }

    if (!closed) {
        diag_.error(span_from(start),
                    "unterminated string literal",
                    "add '\"' to close this string");
        return make(TokenKind::ERROR, std::move(value), start);
    }
    return make(TokenKind::STRING_LITERAL, std::move(value), start);
}

Token Lexer::scan_number(SourceLocation start) {
    std::string raw;
    // Consume optional leading '-' for negative literals
    if (cur() == '-') raw += advance();
    while (!at_end() && std::isdigit(static_cast<unsigned char>(cur()))) {
        raw += advance();
    }
    // Optional fractional part
    if (cur() == '.' && std::isdigit(static_cast<unsigned char>(peek()))) {
        raw += advance();  // consume '.'
        while (!at_end() && std::isdigit(static_cast<unsigned char>(cur()))) {
            raw += advance();
        }
    }
    return make(TokenKind::NUMBER_LITERAL, std::move(raw), start);
}

Token Lexer::scan_slash(SourceLocation start) {
    // At this point we know cur() == '/' but the next char is NOT '/' or '*'
    // (those are handled in skip_whitespace_and_comments).
    // A bare '/' starts a route pattern path-separator.
    advance();  // consume '/'
    return make(TokenKind::SLASH, "/", start);
}

Token Lexer::scan_operator(SourceLocation start) {
    char ch = advance();
    switch (ch) {
        case '=':
            if (cur() == '=') { advance(); return make(TokenKind::EQUAL_EQUAL,   "==", start); }
            break;
        case '!':
            if (cur() == '=') { advance(); return make(TokenKind::NOT_EQUAL,     "!=", start); }
            break;
        case '<':
            if (cur() == '=') { advance(); return make(TokenKind::LESS_EQUAL,    "<=", start); }
            return make(TokenKind::LESS,        "<",  start);
        case '>':
            if (cur() == '=') { advance(); return make(TokenKind::GREATER_EQUAL, ">=", start); }
            return make(TokenKind::GREATER,     ">",  start);
        default:
            break;
    }
    return scan_error(start, ch);
}

Token Lexer::scan_error(SourceLocation start, char ch) {
    std::string text(1, ch);
    diag_.error(span_from(start),
                std::format("unexpected character '{}'", ch));
    return make(TokenKind::ERROR, std::move(text), start);
}

// ---------------------------------------------------------------------------
// Token-building helpers
// ---------------------------------------------------------------------------

SourceSpan Lexer::span_from(const SourceLocation& start) const {
    return {start, here()};
}

Token Lexer::make(TokenKind k, std::string value, SourceLocation start) const {
    return {k, std::move(value), span_from(start)};
}

Token Lexer::make(TokenKind k, SourceLocation start) const {
    return {k, std::string(token_kind_name(k)), span_from(start)};
}

} // namespace safeapi
