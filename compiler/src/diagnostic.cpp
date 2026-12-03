// safeapi/diagnostic.cpp – DiagnosticEngine implementation.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "diagnostic.hpp"

#include <algorithm>
#include <sstream>
#include <string>

namespace safeapi {

// ---------------------------------------------------------------------------
// Severity
// ---------------------------------------------------------------------------

std::string_view severity_name(Severity s) {
    switch (s) {
        case Severity::Error:   return "error";
        case Severity::Warning: return "warning";
        case Severity::Note:    return "note";
    }
    return "unknown";
}

// ---------------------------------------------------------------------------
// Diagnostic factories
// ---------------------------------------------------------------------------

Diagnostic Diagnostic::error(SourceSpan span, std::string message,
                              std::optional<std::string> hint) {
    Diagnostic d;
    d.severity = Severity::Error;
    d.span     = span;
    d.message  = std::move(message);
    d.hint     = std::move(hint);
    return d;
}

Diagnostic Diagnostic::warning(SourceSpan span, std::string message,
                                std::optional<std::string> hint) {
    Diagnostic d;
    d.severity = Severity::Warning;
    d.span     = span;
    d.message  = std::move(message);
    d.hint     = std::move(hint);
    return d;
}

Diagnostic Diagnostic::note(SourceSpan span, std::string message) {
    Diagnostic d;
    d.severity = Severity::Note;
    d.span     = span;
    d.message  = std::move(message);
    return d;
}

// ---------------------------------------------------------------------------
// DiagnosticEngine
// ---------------------------------------------------------------------------

Diagnostic& DiagnosticEngine::emit(Diagnostic d) {
    if (d.is_error())        ++error_count_;
    else if (d.is_warning()) ++warning_count_;
    if (on_emit_) on_emit_(d);
    diagnostics_.push_back(std::move(d));
    return diagnostics_.back();
}

Diagnostic& DiagnosticEngine::error(SourceSpan span, std::string message,
                                     std::optional<std::string> hint) {
    return emit(Diagnostic::error(span, std::move(message), std::move(hint)));
}

Diagnostic& DiagnosticEngine::warning(SourceSpan span, std::string message,
                                       std::optional<std::string> hint) {
    return emit(Diagnostic::warning(span, std::move(message), std::move(hint)));
}

Diagnostic& DiagnosticEngine::note(SourceSpan span, std::string message) {
    return emit(Diagnostic::note(span, std::move(message)));
}

void DiagnosticEngine::expected(TokenKind expected_kind, const Token& got) {
    std::string msg = "expected ";
    msg += token_kind_name(expected_kind);
    msg += ", found ";
    msg += got.kind_name();
    if (!got.value.empty() && got.kind == TokenKind::IDENTIFIER) {
        msg += " '";
        msg += got.value;
        msg += '\'';
    }
    error(got.span, std::move(msg));
}

void DiagnosticEngine::expected(std::string_view what, const Token& got) {
    std::string msg = "expected ";
    msg += what;
    msg += ", found ";
    msg += got.kind_name();
    if (!got.value.empty() && got.kind == TokenKind::IDENTIFIER) {
        msg += " '";
        msg += got.value;
        msg += '\'';
    }
    error(got.span, std::move(msg));
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

std::string DiagnosticEngine::render_location(const SourceLocation& loc) const {
    std::string result;
    if (source_file_) result += source_file_->name();
    result += ':';
    result += std::to_string(loc.line);
    result += ':';
    result += std::to_string(loc.column);
    return result;
}

std::string DiagnosticEngine::render_snippet(const SourceSpan& span) const {
    if (!source_file_) return {};

    uint32_t line_num = span.start.line;
    std::string_view line = source_file_->line_text(line_num);

    // Clamp column to line length
    uint32_t col_start = std::min<uint32_t>(span.start.column - 1,
                                            static_cast<uint32_t>(line.size()));
    uint32_t col_end   = (span.start.line == span.end.line)
                             ? std::min<uint32_t>(span.end.column - 1,
                                                  static_cast<uint32_t>(line.size()))
                             : static_cast<uint32_t>(line.size());
    if (col_end < col_start) col_end = col_start + 1;

    std::string result;
    result += "    | ";
    result += line;
    result += '\n';
    result += "    | ";
    result += std::string(col_start, ' ');
    uint32_t underline_len = std::max<uint32_t>(1, col_end - col_start);
    result += std::string(underline_len, '^');
    result += '\n';
    return result;
}

std::string DiagnosticEngine::render(const Diagnostic& d) const {
    std::string result;
    // Header line: "file:line:col: error: message"
    result += render_location(d.span.start);
    result += ": ";
    result += severity_name(d.severity);
    result += ": ";
    result += d.message;
    result += '\n';

    // Source snippet
    result += render_snippet(d.span);

    // Hint
    if (d.hint) {
        result += "    hint: ";
        result += *d.hint;
        result += '\n';
    }

    // Related
    for (const auto& rel : d.related) {
        result += render_location(rel.span.start);
        result += ": note: ";
        result += rel.message;
        result += '\n';
        result += render_snippet(rel.span);
    }

    return result;
}

std::string DiagnosticEngine::render() const {
    std::string out;
    for (const auto& d : diagnostics_) {
        out += render(d);
    }
    // Summary line
    if (error_count_ > 0 || warning_count_ > 0) {
        out += "compilation finished with ";
        out += std::to_string(error_count_);
        out += " error(s), ";
        out += std::to_string(warning_count_);
        out += " warning(s)\n";
    }
    return out;
}

std::string DiagnosticEngine::to_json() const {
    std::ostringstream o;
    o << "[\n";
    bool first = true;
    for (const auto& d : diagnostics_) {
        if (!first) o << ",\n";
        o << "  {\n";
        o << "    \"severity\": \"" << severity_name(d.severity) << "\",\n";
        o << "    \"message\": \"";
        for (char c : d.message) {
            if (c == '"')  o << "\\\"";
            else if (c == '\\') o << "\\\\";
            else if (c == '\n') o << "\\n";
            else o << c;
        }
        o << "\",\n";
        o << "    \"line\": "   << d.span.start.line   << ",\n";
        o << "    \"col\": "    << d.span.start.column << "\n";
        o << "  }";
        first = false;
    }
    o << "\n]";
    return o.str();
}

} // namespace safeapi
