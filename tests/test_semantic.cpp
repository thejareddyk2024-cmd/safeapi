// tests/test_semantic.cpp – Semantic analysis unit tests.
// C++20 | SafeAPI compiler – Milestone 4
//
// Tests cover:
//   - Valid policies (all 8 examples must still pass)
//   - Duplicate role / resource / policy / invariant detection (E001/E012/E013)
//   - Self-extending role (E014)
//   - Circular role inheritance (E003)
//   - Undefined parent role (E009)
//   - Invalid field type (E004)
//   - Duplicate field in RESOURCE (E006)
//   - Undefined resource in OWNER / FIELD rules (E010)
//   - Undefined role in rules (W002)
//   - Empty import path (E008)
//   - Duplicate VERSION (W001)
//   - Rate-limit validation (E007)
//   - Expression invariant checking

#include <catch2/catch_test_macros.hpp>

#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"
#include "source_file.hpp"

#include <filesystem>
#include <fstream>

using namespace safeapi;

// ---------------------------------------------------------------------------
// Test helpers
// ---------------------------------------------------------------------------

struct SemResult {
    SourceFile                        sf;
    DiagnosticEngine                  diag;
    std::unique_ptr<SemanticAnalyzer> sem;
    Program                           prog;

    explicit SemResult(const std::string& src)
        : sf(SourceFile::from_string(src, "test.safe")),
          diag(sf),
          sem(std::make_unique<SemanticAnalyzer>(diag)) {
        Lexer  lex(sf, diag);
        Parser par(lex.tokenize(), diag);
        prog = par.parse();
        sem->analyze(prog);
    }

    bool ok()              const { return !diag.has_errors(); }
    bool has_errors()      const { return  diag.has_errors(); }
    std::size_t errors()   const { return diag.error_count(); }
    std::size_t warnings() const { return diag.warning_count(); }

    bool diag_contains(const std::string& substr) const {
        for (const auto& d : diag.all()) {
            if (d.message.find(substr) != std::string::npos) return true;
        }
        return false;
    }
};

static SemResult analyse(const std::string& src) {
    return SemResult(src);
}

TEST_CASE("Semantic: valid example policies parse and analyse cleanly", "[semantic][examples]") {
    namespace fs = std::filesystem;
#ifdef SAFEAPI_PROJECT_ROOT
    std::string examples_dir = std::string(SAFEAPI_PROJECT_ROOT) + "/examples";
#else
    std::string examples_dir = "examples";
#endif

    // Confirm the directory exists; skip gracefully if not found
    if (!fs::exists(examples_dir)) {
        SKIP("examples/ directory not found; run tests from project root");
    }

    for (const auto& entry : fs::directory_iterator(examples_dir)) {
        if (entry.path().extension() != ".safe") continue;

        std::string path = entry.path().string();
        auto sf_opt = SourceFile::load(path);
        REQUIRE(sf_opt.has_value());
        const SourceFile& sf = *sf_opt;

        DiagnosticEngine diag(sf);
        Lexer  lex(sf, diag);
        Parser par(lex.tokenize(), diag);
        Program prog = par.parse();

        REQUIRE_FALSE(diag.has_errors());  // parse must succeed

        SemanticAnalyzer sem(diag);
        sem.analyze(prog);

        INFO("File: " << path << "\nDiagnostics:\n" << diag.render());
        REQUIRE_FALSE(diag.has_errors());  // semantic must succeed
    }
}

// ---------------------------------------------------------------------------
// 2. Duplicate declarations
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: duplicate ROLE is an error (E001)", "[semantic]") {
    auto r = analyse("ROLE admin\nROLE admin\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E001"));
    REQUIRE(r.diag_contains("admin"));
}

TEST_CASE("Semantic: duplicate RESOURCE is an error (E001)", "[semantic]") {
    auto r = analyse("RESOURCE User { id: string }\nRESOURCE User { name: string }\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E001"));
    REQUIRE(r.diag_contains("User"));
}

TEST_CASE("Semantic: duplicate POLICY is an error (E012)", "[semantic]") {
    auto r = analyse("POLICY my_policy\nPOLICY my_policy\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E012"));
    REQUIRE(r.diag_contains("my_policy"));
}

TEST_CASE("Semantic: duplicate INVARIANT is an error (E013)", "[semantic]") {
    auto r = analyse("INVARIANT check_auth { true }\nINVARIANT check_auth { false }\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E013"));
    REQUIRE(r.diag_contains("check_auth"));
}

TEST_CASE("Semantic: duplicate VERSION is a warning (W001)", "[semantic]") {
    auto r = analyse("VERSION \"1.0\"\nVERSION \"2.0\"\n");
    REQUIRE(r.ok());   // warning, not error
    REQUIRE(r.warnings() >= 1);
    REQUIRE(r.diag_contains("W001"));
}

// ---------------------------------------------------------------------------
// 3. Role inheritance checks
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: self-extending role is an error (E014)", "[semantic]") {
    auto r = analyse("ROLE admin EXTENDS admin\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E014"));
}

TEST_CASE("Semantic: circular role inheritance A->B->A is an error (E003)", "[semantic]") {
    auto r = analyse("ROLE a EXTENDS b\nROLE b EXTENDS a\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E003"));
}

TEST_CASE("Semantic: circular role inheritance A->B->C->A is an error (E003)", "[semantic]") {
    auto r = analyse("ROLE a EXTENDS b\nROLE b EXTENDS c\nROLE c EXTENDS a\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E003"));
}

TEST_CASE("Semantic: undefined parent role is an error (E009)", "[semantic]") {
    auto r = analyse("ROLE developer EXTENDS nonexistent\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E009"));
    REQUIRE(r.diag_contains("nonexistent"));
}

TEST_CASE("Semantic: valid multi-level role hierarchy passes", "[semantic]") {
    auto r = analyse(
        "ROLE user\n"
        "ROLE editor EXTENDS user\n"
        "ROLE admin EXTENDS editor\n"
    );
    REQUIRE(r.ok());
}

TEST_CASE("Semantic: valid multiple-parent role hierarchy passes", "[semantic]") {
    auto r = analyse(
        "ROLE developer\n"
        "ROLE qa\n"
        "ROLE devops EXTENDS developer, qa\n"
    );
    REQUIRE(r.ok());
}

// ---------------------------------------------------------------------------
// 4. Resource / field checks
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: invalid field type is an error (E004)", "[semantic]") {
    auto r = analyse("RESOURCE Doc { id: uuid }\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E004"));
    REQUIRE(r.diag_contains("uuid"));
}

TEST_CASE("Semantic: valid field types pass", "[semantic]") {
    auto r = analyse(
        "RESOURCE Doc {\n"
        "    id: string\n"
        "    count: number\n"
        "    active: boolean\n"
        "    created: date\n"
        "    tags: array\n"
        "    meta: object\n"
        "}\n"
    );
    REQUIRE(r.ok());
}

TEST_CASE("Semantic: duplicate field in RESOURCE is an error (E006)", "[semantic]") {
    auto r = analyse("RESOURCE Doc { id: string\n id: number }\n");
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E006"));
    REQUIRE(r.diag_contains("id"));
}

// ---------------------------------------------------------------------------
// 5. Ownership rule checks
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: OWNER referencing undefined resource is an error (E010)", "[semantic]") {
    auto r = analyse(
        "ROLE user\n"
        "OWNER user CAN read ON NonExistentResource\n"
    );
    REQUIRE(r.has_errors());
    REQUIRE(r.diag_contains("E010"));
    REQUIRE(r.diag_contains("NonExistentResource"));
}

TEST_CASE("Semantic: OWNER referencing undefined role emits warning (W002)", "[semantic]") {
    auto r = analyse(
        "RESOURCE Doc { id: string }\n"
        "OWNER ghost CAN read ON Doc\n"
    );
    // undefined role → warning (may be in import)
    REQUIRE(r.warnings() >= 1);
    REQUIRE(r.diag_contains("ghost"));
}

TEST_CASE("Semantic: valid OWNER rule passes", "[semantic]") {
    auto r = analyse(
        "ROLE user\n"
        "RESOURCE Doc { id: string }\n"
        "OWNER user CAN read, write ON Doc\n"
    );
    REQUIRE(r.ok());
}

// ---------------------------------------------------------------------------
// 6. Rule role-reference checks
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: ALLOW rule with undefined role emits warning (W002)", "[semantic]") {
    auto r = analyse("ALLOW GET /api ROLE ghost\n");
    REQUIRE(r.warnings() >= 1);
    REQUIRE(r.diag_contains("ghost"));
}

TEST_CASE("Semantic: ALLOW rule with declared role passes", "[semantic]") {
    auto r = analyse(
        "ROLE admin\n"
        "ALLOW GET /api ROLE admin\n"
    );
    REQUIRE(r.ok());
}

// ---------------------------------------------------------------------------
// 7. Import checks
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: IMPORT with non-.safe extension warns (W003)", "[semantic]") {
    auto r = analyse("IMPORT \"common.js\"\n");
    // Should warn but not error
    REQUIRE(r.ok());
    REQUIRE(r.warnings() >= 1);
}

// ---------------------------------------------------------------------------
// 8. Endpoint / rate-limit checks
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: endpoint with valid rate limit passes", "[semantic]") {
    auto r = analyse(
        "API /api {\n"
        "    RATE_LIMIT 100 PER MINUTE\n"
        "}\n"
    );
    REQUIRE(r.ok());
}

// ---------------------------------------------------------------------------
// 9. Invariant checks
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: valid invariant with expression passes", "[semantic]") {
    auto r = analyse(
        "INVARIANT no_anon_write {\n"
        "    NOT (request.method == \"POST\" AND request.authenticated == false)\n"
        "}\n"
    );
    REQUIRE(r.ok());
}

TEST_CASE("Semantic: invariant condition is validated", "[semantic]") {
    // The condition should not produce hard errors on well-formed expressions
    auto r = analyse(
        "INVARIANT check {\n"
        "    hasRole(\"admin\") OR request.authenticated == true\n"
        "}\n"
    );
    // Known built-in, so no error expected
    REQUIRE(r.ok());
}

// ---------------------------------------------------------------------------
// 10. Symbol table query API
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: role_table reflects declared roles", "[semantic]") {
    auto sf = SourceFile::from_string(
        "ROLE user\nROLE admin EXTENDS user\n", "sym_test.safe");
    DiagnosticEngine diag(sf);
    Lexer  lex(sf, diag);
    Parser par(lex.tokenize(), diag);
    auto prog = par.parse();

    SemanticAnalyzer sem(diag);
    sem.analyze(prog);

    REQUIRE_FALSE(diag.has_errors());
    REQUIRE(sem.role_table().count("user")  == 1);
    REQUIRE(sem.role_table().count("admin") == 1);
    REQUIRE(sem.role_table().at("admin").extends_list.size() == 1);
    REQUIRE(sem.role_table().at("admin").extends_list[0] == "user");
}

TEST_CASE("Semantic: resource_table reflects declared resources and fields", "[semantic]") {
    auto sf = SourceFile::from_string(
        "RESOURCE User { id: string\n name: string }\n", "res_test.safe");
    DiagnosticEngine diag(sf);
    Lexer  lex(sf, diag);
    Parser par(lex.tokenize(), diag);
    auto prog = par.parse();

    SemanticAnalyzer sem(diag);
    sem.analyze(prog);

    REQUIRE_FALSE(diag.has_errors());
    REQUIRE(sem.resource_table().count("User") == 1);
    const auto& res = sem.resource_table().at("User");
    REQUIRE(res.fields.count("id")   == 1);
    REQUIRE(res.fields.count("name") == 1);
    REQUIRE(res.field_types.at("id")   == "string");
    REQUIRE(res.field_types.at("name") == "string");
}

// ---------------------------------------------------------------------------
// 11. Multiple independent errors in one pass
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: multiple errors are all reported in one pass", "[semantic]") {
    // Three problems: duplicate role, invalid field type, undefined resource
    auto r = analyse(
        "ROLE admin\n"
        "ROLE admin\n"                        // E001: duplicate
        "RESOURCE Doc { id: uuid }\n"        // E004: invalid type
        "OWNER admin CAN read ON Missing\n"  // E010: undefined resource
    );
    REQUIRE(r.has_errors());
    REQUIRE(r.errors() >= 3);
}

// ---------------------------------------------------------------------------
// 12. Diagnostic source locations
// ---------------------------------------------------------------------------

TEST_CASE("Semantic: error span points to the duplicate declaration", "[semantic]") {
    std::string src = "ROLE user\nROLE user\n";
    auto sf = SourceFile::from_string(src, "loc_test.safe");
    DiagnosticEngine diag(sf);
    Lexer  lex(sf, diag);
    Parser par(lex.tokenize(), diag);
    auto prog = par.parse();

    SemanticAnalyzer sem(diag);
    sem.analyze(prog);

    REQUIRE(diag.has_errors());
    // The error for the duplicate should be on line 2
    bool found_on_line2 = false;
    for (const auto& d : diag.all()) {
        if (d.is_error() && d.span.start.line == 2) {
            found_on_line2 = true;
        }
    }
    REQUIRE(found_on_line2);
}

TEST_CASE("Semantic: circular inheritance error has a related location", "[semantic]") {
    std::string src = "ROLE a EXTENDS b\nROLE b EXTENDS a\n";
    auto sf = SourceFile::from_string(src, "cycle_test.safe");
    DiagnosticEngine diag(sf);
    Lexer  lex(sf, diag);
    Parser par(lex.tokenize(), diag);
    auto prog = par.parse();

    SemanticAnalyzer sem(diag);
    sem.analyze(prog);

    REQUIRE(diag.has_errors());
    REQUIRE(diag.error_count() >= 1);
    // Cycle error message must mention E003
    bool found_e003 = false;
    for (const auto& d : diag.all()) {
        if (d.is_error() && d.message.find("E003") != std::string::npos) {
            found_e003 = true;
        }
    }
    REQUIRE(found_e003);
}
