#pragma once
// safeapi/diagnostic.hpp – Structured syntax diagnostics.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "source_file.hpp"
#include "token.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace safeapi {

// ===========================================================================
// Severity
// ===========================================================================

enum class Severity { Error, Warning, Note };

std::string_view severity_name(Severity s);

// ===========================================================================
// Diagnostic
// ===========================================================================

/// A structured, located diagnostic message.
struct Diagnostic {
    Severity    severity;
    SourceSpan  span;
    std::string message;

    /// Optional code that explains how to fix the problem.
    std::optional<std::string> hint;

    /// Optional secondary note attached to a different location.
    struct Related {
        SourceSpan  span;
        std::string message;
    };
    std::vector<Related> related;

    // Factory helpers
    static Diagnostic error(SourceSpan span, std::string message,
                            std::optional<std::string> hint = {});
    static Diagnostic warning(SourceSpan span, std::string message,
                              std::optional<std::string> hint = {});
    static Diagnostic note(SourceSpan span, std::string message);

    bool is_error()   const { return severity == Severity::Error; }
    bool is_warning() const { return severity == Severity::Warning; }

    Diagnostic& add_related(SourceSpan sp, std::string msg) {
        related.push_back({sp, std::move(msg)});
        return *this;
    }
};

// ===========================================================================
// DiagnosticEngine
// ===========================================================================

/// Collects diagnostics and renders them to a string.
class DiagnosticEngine {
public:
    using Callback = std::function<void(const Diagnostic&)>;

    explicit DiagnosticEngine(const SourceFile* sf = nullptr)
        : source_file_(sf) {}
    explicit DiagnosticEngine(const SourceFile& sf)
        : owned_sf_(std::make_shared<SourceFile>(sf)), source_file_(owned_sf_.get()) {}
    explicit DiagnosticEngine(std::shared_ptr<const SourceFile> sf)
        : owned_sf_(std::move(sf)), source_file_(owned_sf_.get()) {}

    void set_source_file(const SourceFile& sf) {
        owned_sf_ = std::make_shared<SourceFile>(sf);
        source_file_ = owned_sf_.get();
    }
    void set_source_file(std::shared_ptr<const SourceFile> sf) {
        owned_sf_ = std::move(sf);
        source_file_ = owned_sf_.get();
    }

    // -----------------------------------------------------------------------
    // Emit helpers
    // -----------------------------------------------------------------------

    Diagnostic& emit(Diagnostic d);

    Diagnostic& error(SourceSpan span, std::string message,
                       std::optional<std::string> hint = {});
    Diagnostic& warning(SourceSpan span, std::string message,
                         std::optional<std::string> hint = {});
    Diagnostic& note(SourceSpan span, std::string message);

    /// Convenience: emit "expected X, got Y" style error.
    void expected(TokenKind expected_kind, const Token& got);
    void expected(std::string_view what, const Token& got);

    // -----------------------------------------------------------------------
    // Queries
    // -----------------------------------------------------------------------

    bool has_errors() const { return error_count_ > 0; }
    std::size_t error_count()   const { return error_count_; }
    std::size_t warning_count() const { return warning_count_; }

    const std::vector<Diagnostic>& all() const { return diagnostics_; }

    // -----------------------------------------------------------------------
    // Rendering
    // -----------------------------------------------------------------------

    /// Render all diagnostics to a human-readable string with source snippets.
    std::string render() const;

    /// Render a single diagnostic.
    std::string render(const Diagnostic& d) const;

    /// Serialize all diagnostics to a JSON array string.
    std::string to_json() const;

    void on_emit(Callback cb) { on_emit_ = std::move(cb); }

private:
    std::shared_ptr<const SourceFile> owned_sf_ = nullptr;
    const SourceFile*       source_file_ = nullptr;
    std::vector<Diagnostic> diagnostics_;
    std::size_t error_count_   = 0;
    std::size_t warning_count_ = 0;
    Callback    on_emit_;

    std::string render_location(const SourceLocation& loc) const;
    std::string render_snippet(const SourceSpan& span) const;
};

} // namespace safeapi
