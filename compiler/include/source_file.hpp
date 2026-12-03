#pragma once
// safeapi/source_file.hpp – Source-file loading, location and span types.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace safeapi {

// ---------------------------------------------------------------------------
// Source location
// ---------------------------------------------------------------------------

/// Zero-based byte offset into the source buffer.
using Offset = uint32_t;

/// One-based line / column pair for human-readable diagnostics.
struct SourceLocation {
    uint32_t line   = 1;  ///< 1-based line number
    uint32_t column = 1;  ///< 1-based column number (UTF-8 code-unit count)
    Offset   offset = 0;  ///< 0-based byte offset in source buffer

    constexpr SourceLocation() = default;
    constexpr SourceLocation(uint32_t l, uint32_t c, Offset o)
        : line(l), column(c), offset(o) {}

    bool operator==(const SourceLocation&) const = default;
    bool operator<(const SourceLocation& o) const { return offset < o.offset; }
};

/// Half-open byte range [start, end) with human-readable endpoints.
struct SourceSpan {
    SourceLocation start;
    SourceLocation end;   ///< Points one past the last character of the span.

    constexpr SourceSpan() = default;
    constexpr SourceSpan(SourceLocation s, SourceLocation e)
        : start(s), end(e) {}
    /// Single-location span (zero-length).
    explicit constexpr SourceSpan(SourceLocation loc) : start(loc), end(loc) {}

    /// Number of bytes covered.
    uint32_t length() const {
        return end.offset >= start.offset ? (end.offset - start.offset) : 0;
    }

    bool is_empty() const { return length() == 0; }

    /// Merge two spans into one that covers both.
    static SourceSpan merge(const SourceSpan& a, const SourceSpan& b) {
        SourceSpan s;
        s.start = (a.start < b.start) ? a.start : b.start;
        s.end   = (a.end < b.end)     ? b.end   : a.end;
        return s;
    }
};

// ---------------------------------------------------------------------------
// SourceFile
// ---------------------------------------------------------------------------

/// Owns the raw source text and provides efficient line-offset lookup.
class SourceFile {
public:
    /// Load source from a filesystem path.  Returns nullopt on I/O error.
    static std::optional<SourceFile> load(const std::filesystem::path& path);

    /// Wrap an in-memory string (used by tests).
    static SourceFile from_string(std::string source,
                                  std::string name = "<anonymous>");

    // Observers -----------------------------------------------------------

    std::string_view text()     const { return text_; }
    const std::string& name()   const { return name_; }
    std::size_t size()          const { return text_.size(); }
    bool empty()                const { return text_.empty(); }

    /// Return the text of a single line (1-based), without the newline.
    std::string_view line_text(uint32_t line_number) const;

    /// Compute a SourceLocation from a raw byte offset.
    SourceLocation location_at(Offset offset) const;

    /// Extract the source snippet for a given span (may be multi-line).
    std::string snippet(const SourceSpan& span) const;

private:
    SourceFile() = default;

    std::string text_;
    std::string name_;

    /// Sorted vector of byte offsets where each *line* starts (line_starts_[0]
    /// == 0 is the offset of line 1).
    std::vector<Offset> line_starts_;

    void build_line_table();
};

} // namespace safeapi
