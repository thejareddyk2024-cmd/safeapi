// tests/test_lexer.cpp – Unit tests for the SafeAPI C++20 handwritten lexer.
// C++20 | SafeAPI compiler front-end

#include <catch2/catch_test_macros.hpp>
#include "diagnostic.hpp"
#include "lexer.hpp"
#include "source_file.hpp"

using namespace safeapi;

static std::vector<Token> tokenize_string(const std::string& input, DiagnosticEngine* out_diag = nullptr) {
    auto sf = SourceFile::from_string(input, "test.safe");
    DiagnosticEngine local_diag(sf);
    DiagnosticEngine& diag = out_diag ? *out_diag : local_diag;
    if (out_diag) diag.set_source_file(sf);
    Lexer lexer(sf, diag);
    return lexer.tokenize();
}

TEST_CASE("Lexer tokenizes all language keywords", "[lexer]") {
    std::string src = "ALLOW DENY API ROLE RESOURCE REQUIRE AUTHENTICATION "
                      "RATE_LIMIT PER SECOND MINUTE HOUR DAY DESCRIPTION "
                      "IF AND OR NOT EXPECT REQUEST AS WITH EXTENDS "
                      "PERMISSIONS OWNER CAN ON FOR INVARIANT TEST STATUS "
                      "VERSION IMPORT POLICY FIELD";
    auto tokens = tokenize_string(src);

    std::vector<TokenKind> expected = {
        TokenKind::ALLOW, TokenKind::DENY, TokenKind::API, TokenKind::ROLE,
        TokenKind::RESOURCE, TokenKind::REQUIRE, TokenKind::AUTHENTICATION,
        TokenKind::RATE_LIMIT, TokenKind::PER, TokenKind::SECOND,
        TokenKind::MINUTE, TokenKind::HOUR, TokenKind::DAY,
        TokenKind::DESCRIPTION, TokenKind::IF, TokenKind::AND,
        TokenKind::OR, TokenKind::NOT, TokenKind::EXPECT,
        TokenKind::REQUEST, TokenKind::AS, TokenKind::WITH,
        TokenKind::EXTENDS, TokenKind::PERMISSIONS, TokenKind::OWNER,
        TokenKind::CAN, TokenKind::ON, TokenKind::FOR,
        TokenKind::INVARIANT, TokenKind::TEST, TokenKind::STATUS,
        TokenKind::VERSION, TokenKind::IMPORT, TokenKind::POLICY,
        TokenKind::FIELD, TokenKind::END_OF_FILE
    };

    REQUIRE(tokens.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        REQUIRE(tokens[i].kind == expected[i]);
    }
}

TEST_CASE("Lexer tokenizes HTTP methods", "[lexer]") {
    std::string src = "GET POST PUT PATCH DELETE HEAD OPTIONS *";
    auto tokens = tokenize_string(src);

    REQUIRE(tokens.size() == 9);
    REQUIRE(tokens[0].kind == TokenKind::GET);
    REQUIRE(tokens[1].kind == TokenKind::POST);
    REQUIRE(tokens[2].kind == TokenKind::PUT);
    REQUIRE(tokens[3].kind == TokenKind::PATCH);
    REQUIRE(tokens[4].kind == TokenKind::DELETE);
    REQUIRE(tokens[5].kind == TokenKind::HEAD);
    REQUIRE(tokens[6].kind == TokenKind::OPTIONS);
    REQUIRE(tokens[7].kind == TokenKind::STAR);
    REQUIRE(tokens[8].kind == TokenKind::END_OF_FILE);
}

TEST_CASE("Lexer tokenizes type keywords and literals", "[lexer]") {
    std::string src = "string number boolean date object true false NULL null";
    auto tokens = tokenize_string(src);

    REQUIRE(tokens.size() == 10);
    REQUIRE(tokens[0].kind == TokenKind::STRING);
    REQUIRE(tokens[1].kind == TokenKind::NUMBER);
    REQUIRE(tokens[2].kind == TokenKind::BOOLEAN);
    REQUIRE(tokens[3].kind == TokenKind::DATE);
    REQUIRE(tokens[4].kind == TokenKind::OBJECT);
    REQUIRE(tokens[5].kind == TokenKind::TRUE_KW);
    REQUIRE(tokens[6].kind == TokenKind::FALSE_KW);
    REQUIRE(tokens[7].kind == TokenKind::NULL_KW);
    REQUIRE(tokens[8].kind == TokenKind::NULL_KW);
    REQUIRE(tokens[9].kind == TokenKind::END_OF_FILE);
}

TEST_CASE("Lexer tokenizes identifiers and kebab-case words", "[lexer]") {
    std::string src = "user admin role_name user_123 my-post document-api";
    auto tokens = tokenize_string(src);

    REQUIRE(tokens.size() == 7);
    for (int i = 0; i < 6; ++i) {
        REQUIRE(tokens[i].kind == TokenKind::IDENTIFIER);
    }
    REQUIRE(tokens[0].value == "user");
    REQUIRE(tokens[1].value == "admin");
    REQUIRE(tokens[2].value == "role_name");
    REQUIRE(tokens[3].value == "user_123");
    REQUIRE(tokens[4].value == "my-post");
    REQUIRE(tokens[5].value == "document-api");
    REQUIRE(tokens[6].kind == TokenKind::END_OF_FILE);
}

TEST_CASE("Lexer tokenizes numbers (integer, float, negative)", "[lexer]") {
    std::string src = "0 42 1000 3.14 0.5 -1 -42.5";
    auto tokens = tokenize_string(src);

    REQUIRE(tokens.size() == 8);
    for (int i = 0; i < 7; ++i) {
        REQUIRE(tokens[i].kind == TokenKind::NUMBER_LITERAL);
    }
    REQUIRE(tokens[0].value == "0");
    REQUIRE(tokens[1].value == "42");
    REQUIRE(tokens[2].value == "1000");
    REQUIRE(tokens[3].value == "3.14");
    REQUIRE(tokens[4].value == "0.5");
    REQUIRE(tokens[5].value == "-1");
    REQUIRE(tokens[6].value == "-42.5");
    REQUIRE(tokens[7].kind == TokenKind::END_OF_FILE);
}

TEST_CASE("Lexer tokenizes string literals and escape sequences", "[lexer]") {
    SECTION("Valid strings") {
        std::string src = R"("hello" "escaped \"quotes\"" "tab\tnewline\nslash\\")";
        auto tokens = tokenize_string(src);

        REQUIRE(tokens.size() == 4);
        REQUIRE(tokens[0].kind == TokenKind::STRING_LITERAL);
        REQUIRE(tokens[0].value == "hello");

        REQUIRE(tokens[1].kind == TokenKind::STRING_LITERAL);
        REQUIRE(tokens[1].value == "escaped \"quotes\"");

        REQUIRE(tokens[2].kind == TokenKind::STRING_LITERAL);
        REQUIRE(tokens[2].value == "tab\tnewline\nslash\\");

        REQUIRE(tokens[3].kind == TokenKind::END_OF_FILE);
    }

    SECTION("Unterminated string emits diagnostic") {
        std::string src = "\"unterminated string\nALLOW GET";
        DiagnosticEngine diag;
        auto tokens = tokenize_string(src, &diag);

        REQUIRE(diag.has_errors());
        // Lexer returns ERROR token for unterminated string (not STRING_LITERAL)
        REQUIRE(tokens[0].kind == TokenKind::ERROR);
    }

    SECTION("Invalid escape emits warning/error") {
        std::string src = "\"invalid \\z escape\"";
        DiagnosticEngine diag;
        auto tokens = tokenize_string(src, &diag);

        REQUIRE(diag.has_errors());
        REQUIRE(tokens[0].value == "invalid z escape");
    }
}

TEST_CASE("Lexer tokenizes operators and punctuation", "[lexer]") {
    std::string src = "== != < <= > >= ( ) { } , . : ;";
    auto tokens = tokenize_string(src);

    std::vector<TokenKind> expected = {
        TokenKind::EQUAL_EQUAL, TokenKind::NOT_EQUAL, TokenKind::LESS,
        TokenKind::LESS_EQUAL, TokenKind::GREATER, TokenKind::GREATER_EQUAL,
        TokenKind::LPAREN, TokenKind::RPAREN, TokenKind::LBRACE, TokenKind::RBRACE,
        TokenKind::COMMA, TokenKind::DOT, TokenKind::COLON, TokenKind::SEMICOLON,
        TokenKind::END_OF_FILE
    };

    REQUIRE(tokens.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        REQUIRE(tokens[i].kind == expected[i]);
    }
}

TEST_CASE("Lexer skips single-line and multi-line comments", "[lexer]") {
    std::string src = "// This is a comment\n"
                      "API /users // Inline comment\n"
                      "/* Multi\n"
                      "   line\n"
                      "   comment */\n"
                      "ALLOW GET ROLE user\n";
    auto tokens = tokenize_string(src);

    REQUIRE(tokens.size() == 8);
    REQUIRE(tokens[0].kind == TokenKind::API);
    REQUIRE(tokens[1].kind == TokenKind::SLASH);
    REQUIRE(tokens[2].kind == TokenKind::IDENTIFIER);
    REQUIRE(tokens[2].value == "users");
    REQUIRE(tokens[3].kind == TokenKind::ALLOW);
    REQUIRE(tokens[4].kind == TokenKind::GET);
    REQUIRE(tokens[5].kind == TokenKind::ROLE);
    REQUIRE(tokens[6].kind == TokenKind::IDENTIFIER);
    REQUIRE(tokens[6].value == "user");
    REQUIRE(tokens[7].kind == TokenKind::END_OF_FILE);
}

TEST_CASE("Lexer distinguishes route wildcards from block comments", "[lexer]") {
    std::string src = "ALLOW * /admin/* ROLE admin";
    auto tokens = tokenize_string(src);

    // ALLOW STAR SLASH "admin" SLASH STAR ROLE "admin" EOF = 9 tokens
    REQUIRE(tokens.size() == 9);
    REQUIRE(tokens[0].kind == TokenKind::ALLOW);
    REQUIRE(tokens[1].kind == TokenKind::STAR);
    REQUIRE(tokens[2].kind == TokenKind::SLASH);
    REQUIRE(tokens[3].kind == TokenKind::IDENTIFIER);
    REQUIRE(tokens[3].value == "admin");
    REQUIRE(tokens[4].kind == TokenKind::SLASH);
    REQUIRE(tokens[5].kind == TokenKind::STAR);
    REQUIRE(tokens[6].kind == TokenKind::ROLE);
    REQUIRE(tokens[7].kind == TokenKind::IDENTIFIER);
    REQUIRE(tokens[7].value == "admin");
    REQUIRE(tokens[8].kind == TokenKind::END_OF_FILE);
}

TEST_CASE("Lexer reports unclosed block comments", "[lexer]") {
    std::string src = "API /test /* unclosed comment";
    DiagnosticEngine diag;
    auto tokens = tokenize_string(src, &diag);

    REQUIRE(diag.has_errors());
    REQUIRE(tokens.size() >= 3);
    REQUIRE(tokens.back().kind == TokenKind::END_OF_FILE);
}

TEST_CASE("Lexer resiliently handles invalid characters", "[lexer]") {
    std::string src = "ALLOW @#$ GET";
    DiagnosticEngine diag;
    auto tokens = tokenize_string(src, &diag);

    REQUIRE(diag.has_errors());
    REQUIRE(tokens.size() >= 5);
    REQUIRE(tokens[0].kind == TokenKind::ALLOW);
    REQUIRE(tokens[1].kind == TokenKind::ERROR);
    REQUIRE(tokens[2].kind == TokenKind::ERROR);
    REQUIRE(tokens[3].kind == TokenKind::ERROR);
    REQUIRE(tokens[4].kind == TokenKind::GET);
}

TEST_CASE("Lexer preserves accurate source spans on tokens", "[lexer]") {
    std::string src = "API /users\nALLOW GET";
    auto tokens = tokenize_string(src);

    // API: line 1, col 1, offset 0, len 3
    REQUIRE(tokens[0].kind == TokenKind::API);
    REQUIRE(tokens[0].span.start.line == 1);
    REQUIRE(tokens[0].span.start.column == 1);
    REQUIRE(tokens[0].span.start.offset == 0);
    REQUIRE(tokens[0].span.length() == 3);

    // ALLOW: line 2, col 1, offset 11, len 5
    REQUIRE(tokens[3].kind == TokenKind::ALLOW);
    REQUIRE(tokens[3].span.start.line == 2);
    REQUIRE(tokens[3].span.start.column == 1);
    REQUIRE(tokens[3].span.start.offset == 11);
    REQUIRE(tokens[3].span.length() == 5);
}
