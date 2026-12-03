// tests/test_source_file.cpp – Unit tests for SourceFile, SourceLocation, SourceSpan.
// C++20 | SafeAPI compiler front-end

#include <catch2/catch_test_macros.hpp>
#include "source_file.hpp"

#include <filesystem>
#include <fstream>

using namespace safeapi;

TEST_CASE("SourceFile from string handles empty and simple buffers", "[source_file]") {
    auto sf = SourceFile::from_string("", "empty.safe");
    REQUIRE(sf.empty());
    REQUIRE(sf.size() == 0);
    REQUIRE(sf.name() == "empty.safe");
    REQUIRE(sf.text() == "");

    auto loc = sf.location_at(0);
    REQUIRE(loc.line == 1);
    REQUIRE(loc.column == 1);
    REQUIRE(loc.offset == 0);
}

TEST_CASE("SourceFile line lookup and locations", "[source_file]") {
    std::string content = "API /users\nREQUIRE AUTHENTICATION\nALLOW GET ROLE admin\n";
    auto sf = SourceFile::from_string(content, "test.safe");

    REQUIRE(!sf.empty());
    REQUIRE(sf.size() == content.size());
    REQUIRE(sf.name() == "test.safe");

    // Line 1: "API /users"
    REQUIRE(sf.line_text(1) == "API /users");
    // Line 2: "REQUIRE AUTHENTICATION"
    REQUIRE(sf.line_text(2) == "REQUIRE AUTHENTICATION");
    // Line 3: "ALLOW GET ROLE admin"
    REQUIRE(sf.line_text(3) == "ALLOW GET ROLE admin");
    // Out-of-bounds line
    REQUIRE(sf.line_text(0) == "");
    REQUIRE(sf.line_text(99) == "");

    // Location at offset 0 (start of line 1: 'A')
    auto loc0 = sf.location_at(0);
    REQUIRE(loc0.line == 1);
    REQUIRE(loc0.column == 1);
    REQUIRE(loc0.offset == 0);

    // Location at offset 11 (start of line 2: 'R')
    auto loc11 = sf.location_at(11);
    REQUIRE(loc11.line == 2);
    REQUIRE(loc11.column == 1);
    REQUIRE(loc11.offset == 11);

    // Location within line 2 (offset 19: 'A' in AUTHENTICATION)
    auto loc19 = sf.location_at(19);
    REQUIRE(loc19.line == 2);
    REQUIRE(loc19.column == 9);
    REQUIRE(loc19.offset == 19);
}

TEST_CASE("SourceSpan properties and merge", "[source_file]") {
    SourceLocation l1(1, 1, 0);
    SourceLocation l2(1, 5, 4);
    SourceLocation l3(2, 10, 20);

    SourceSpan span1(l1, l2);
    REQUIRE(span1.length() == 4);
    REQUIRE(!span1.is_empty());

    SourceSpan empty_span(l1);
    REQUIRE(empty_span.length() == 0);
    REQUIRE(empty_span.is_empty());

    SourceSpan span2(l2, l3);
    auto merged = SourceSpan::merge(span1, span2);
    REQUIRE(merged.start == l1);
    REQUIRE(merged.end == l3);
    REQUIRE(merged.length() == 20);
}

TEST_CASE("SourceFile snippet extraction", "[source_file]") {
    std::string text = "ROLE admin\nRESOURCE User {\n    id: string\n}\n";
    auto sf = SourceFile::from_string(text, "snippet.safe");

    // Span for "ROLE admin"
    SourceSpan span1(SourceLocation(1, 1, 0), SourceLocation(1, 11, 10));
    REQUIRE(sf.snippet(span1) == "ROLE admin");

    // Span for "id: string" (4 leading spaces push the word to offset 31, col 5)
    SourceSpan span2(SourceLocation(3, 5, 31), SourceLocation(3, 15, 41));
    REQUIRE(sf.snippet(span2) == "id: string");
}

TEST_CASE("SourceFile filesystem loading", "[source_file]") {
    SECTION("Non-existent file returns nullopt") {
        auto opt = SourceFile::load("non_existent_file_safeapi_xyz_123.safe");
        REQUIRE(!opt.has_value());
    }

    SECTION("Existing file loads properly") {
        std::filesystem::path temp_path = std::filesystem::temp_directory_path() / "safeapi_test_source.safe";
        {
            std::ofstream out(temp_path);
            out << "VERSION \"1.0.0\"\nROLE user\n";
        }

        auto opt = SourceFile::load(temp_path);
        REQUIRE(opt.has_value());
        REQUIRE(opt->size() > 0);
        REQUIRE(opt->line_text(1) == "VERSION \"1.0.0\"");
        REQUIRE(opt->line_text(2) == "ROLE user");

        std::filesystem::remove(temp_path);
    }
}
