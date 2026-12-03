// safeapi/source_file.cpp – SourceFile implementation.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "source_file.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

namespace safeapi {

// ---------------------------------------------------------------------------
// Factory methods
// ---------------------------------------------------------------------------

std::optional<SourceFile> SourceFile::load(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return std::nullopt;

    SourceFile sf;
    sf.name_ = path.string();
    std::ostringstream buf;
    buf << ifs.rdbuf();
    sf.text_ = buf.str();
    sf.build_line_table();
    return sf;
}

SourceFile SourceFile::from_string(std::string source, std::string name) {
    SourceFile sf;
    sf.text_ = std::move(source);
    sf.name_ = std::move(name);
    sf.build_line_table();
    return sf;
}

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

void SourceFile::build_line_table() {
    line_starts_.clear();
    line_starts_.push_back(0);  // line 1 starts at offset 0
    for (Offset i = 0; i < static_cast<Offset>(text_.size()); ++i) {
        if (text_[i] == '\n') {
            line_starts_.push_back(i + 1);
        }
    }
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

std::string_view SourceFile::line_text(uint32_t line_number) const {
    if (line_number < 1 || line_number > line_starts_.size()) return {};

    Offset start = line_starts_[line_number - 1];
    Offset end   = (line_number < line_starts_.size())
                       ? line_starts_[line_number]
                       : static_cast<Offset>(text_.size()) + 1;

    // Trim trailing \r\n
    if (end > start && text_[end - 1] == '\n') --end;
    if (end > start && text_[end - 1] == '\r') --end;

    std::string_view sv(text_);
    return sv.substr(start, end - start);
}

SourceLocation SourceFile::location_at(Offset offset) const {
    if (line_starts_.empty()) return {1, 1, offset};

    // Binary-search for the line containing `offset`
    auto it = std::upper_bound(line_starts_.begin(), line_starts_.end(), offset);
    --it;  // now points to the start of the line containing offset

    uint32_t line   = static_cast<uint32_t>(std::distance(line_starts_.begin(), it)) + 1;
    uint32_t column = offset - *it + 1;  // 1-based
    return {line, column, offset};
}

std::string SourceFile::snippet(const SourceSpan& span) const {
    if (span.is_empty() || span.start.offset >= text_.size()) return {};
    Offset end = std::min(static_cast<Offset>(text_.size()), span.end.offset);
    return std::string(text_.substr(span.start.offset, end - span.start.offset));
}

} // namespace safeapi
