#pragma once
// safeapi/lexer.hpp – Hand-written C++20 lexer for SafeAPI.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "diagnostic.hpp"
#include "source_file.hpp"
#include "token.hpp"

#include <string_view>
#include <vector>

namespace safeapi {

// ===========================================================================
// Lexer
// ===========================================================================

/// Converts a raw source buffer into a flat token stream.
///
/// Design notes
/// ============
/// * The lexer is a single-pass, hand-written scanner; no regex or table.
/// * All whitespace and comments are consumed silently (no NEWLINE tokens).
/// * Route patterns are NOT consumed as single tokens here; the lexer emits
///   SLASH / STAR / COLON_PARAM / IDENTIFIER tokens so the parser can build
///   structured path nodes with precise spans.
/// * On invalid input the lexer emits an ERROR token and continues (resilient).
/// * The final token is always END_OF_FILE.
class Lexer {
public:
    /// Construct from an already-loaded source file.
    explicit Lexer(const SourceFile& source, DiagnosticEngine& diag);

    /// Run the full tokenisation and return the token stream.
    std::vector<Token> tokenize();

private:
    const SourceFile&  source_;
    DiagnosticEngine&  diag_;
    std::string_view   text_;    ///< view into source_.text()
    Offset             pos_  = 0;
    uint32_t           line_ = 1;
    uint32_t           col_  = 1;

    // -----------------------------------------------------------------------
    // Low-level character operations
    // -----------------------------------------------------------------------
    char     cur()              const;  ///< Current character (NUL at EOF)
    char     peek(int n = 1)   const;  ///< Lookahead without advancing
    bool     at_end()           const { return pos_ >= static_cast<Offset>(text_.size()); }
    SourceLocation here()       const { return {line_, col_, pos_}; }

    /// Advance one character and update line/col bookkeeping.
    char advance();

    /// Advance while pred(cur()) is true; return number of characters consumed.
    template <typename Pred>
    int advance_while(Pred pred);

    // -----------------------------------------------------------------------
    // Skipping
    // -----------------------------------------------------------------------
    void skip_whitespace_and_comments();
    void skip_line_comment();   ///< After consuming "//"
    void skip_block_comment();  ///< After consuming "/*"

    // -----------------------------------------------------------------------
    // Scanners – each returns one Token starting at `start`
    // -----------------------------------------------------------------------
    Token scan_word(SourceLocation start);           ///< identifier or keyword
    Token scan_string(SourceLocation start);         ///< "..."
    Token scan_number(SourceLocation start);         ///< digits [. digits]
    Token scan_slash(SourceLocation start);          ///< / (or // or /*)
    Token scan_operator(SourceLocation start);       ///< multi-char ops
    Token scan_error(SourceLocation start, char ch); ///< unexpected char

    // Helpers
    SourceSpan span_from(const SourceLocation& start) const;
    Token make(TokenKind k, std::string value, SourceLocation start) const;
    Token make(TokenKind k, SourceLocation start) const;
};

} // namespace safeapi
