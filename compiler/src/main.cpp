// safeapi/main.cpp – SafeAPI compiler driver.
// C++20 | SafeAPI compiler – Milestone 6

#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"
#include "ir.hpp"
#include "codegen.hpp"
#include "typed_ir.hpp"
#include "pass_manager.hpp"
#include "policy_graph.hpp"
#include "security_analyzer.hpp"
#include "diagnostic.hpp"
#include "source_file.hpp"
#include "interpreter.hpp"
#include "optimizer.hpp"
#include "js_codegen.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include "frontend_inspection.hpp"

using namespace safeapi;
namespace fs = std::filesystem;

static void print_usage(const char* prog) {
    std::cout <<
        "SafeAPI Compiler – C++20 Security Policy Compiler\n\n"
        "Usage: " << prog << " <input.safe> [options]\n\n"
        "Options:\n"
        "  -o <file>          Output file (for single-file formats)\n"
        "  --output-dir <d>   Output directory (for -f js bundle)\n"
        "  -f <format>        Output format: json (default), js, ir, graph, security, verify\n"
        "  -v                 Verbose: print each compilation phase\n"
        "  --lex-only         Only run the lexer and dump tokens\n"
        "  --parse-only       Only run lexer+parser; print AST node count\n"
        "  --inspect-front-end Emit tokens, parser trace and statement spans as JSON\n"
        "  --semantic-only    Run lex+parse+semantic; stop before IR\n"
        "  --ir-only          Lower to typed IR and verify; stop before analysis\n"
        "  --no-security      Skip the static security analysis pass\n"
        "  --no-optimize      Skip the IR optimization pass\n"
        "  --verify           Run bounded policy verification and print results\n"
        "  -h, --help         Show this help\n"
        "  --version          Show version\n";
}

static void print_version() {
    std::cout << "SafeAPI Compiler 1.0.0 (Milestone 6 – Interpreter + Optimizer + JS Codegen)\n";
}

// ---------------------------------------------------------------------------
// Tiny AST counter (for --parse-only / -v)
// ---------------------------------------------------------------------------
struct ASTCounter : ASTVisitor {
    std::size_t n = 0;
    void visit(const PolicyDecl&)         override { ++n; }
    void visit(const ImportDecl&)          override { ++n; }
    void visit(const VersionDecl&)         override { ++n; }
    void visit(const RoleDecl&)            override { ++n; }
    void visit(const ResourceDecl&)        override { ++n; }
    void visit(const EndpointDecl&)        override { ++n; }
    void visit(const RuleStmt&)            override { ++n; }
    void visit(const FieldPermissionStmt&) override { ++n; }
    void visit(const OwnershipRule&)       override { ++n; }
    void visit(const InvariantDecl&)       override { ++n; }
    void visit(const TestDecl&)            override { ++n; }
};

// ---------------------------------------------------------------------------
// ISO-8601 UTC timestamp
// ---------------------------------------------------------------------------
static std::string now_iso8601() {
    auto now = std::chrono::system_clock::now();
    auto t   = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main(int argc, char* argv[]) {
    if (argc < 2) { print_usage(argv[0]); return 1; }

    std::string input_path;
    std::string output_path;
    std::string output_dir;
    std::string format = "json";
    bool verbose       = false;
    bool lex_only      = false;
    bool parse_only    = false;
    bool inspect_front_end = false;
    bool semantic_only = false;
    bool ir_only       = false;
    bool no_security   = false;
    bool no_optimize   = false;
    bool do_verify     = false;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "-h" || arg == "--help")    { print_usage(argv[0]); return 0; }
        if (arg == "--version")                { print_version();       return 0; }
        if (arg == "-v")                       { verbose       = true; continue; }
        if (arg == "--lex-only")               { lex_only      = true; continue; }
        if (arg == "--parse-only")             { parse_only    = true; continue; }
        if (arg == "--inspect-front-end")      { inspect_front_end = true; continue; }
        if (arg == "--semantic-only")          { semantic_only = true; continue; }
        if (arg == "--ir-only")                { ir_only       = true; continue; }
        if (arg == "--no-security")            { no_security   = true; continue; }
        if (arg == "--no-optimize")            { no_optimize   = true; continue; }
        if (arg == "--verify")                 { do_verify     = true; continue; }
        if (arg == "-o" && i + 1 < argc)       { output_path = argv[++i]; continue; }
        if (arg == "-f" && i + 1 < argc)       { format = argv[++i]; continue; }
        if (arg == "--output-dir" && i+1<argc) { output_dir = argv[++i]; continue; }
        if (input_path.empty())                { input_path = argv[i]; continue; }
    }

    if (input_path.empty()) {
        std::cerr << "error: no input file\n";
        return 1;
    }

    // =========================================================================
    // Load source
    // =========================================================================
    auto sf_opt = SourceFile::load(input_path);
    if (!sf_opt) {
        std::cerr << std::format("error: cannot open '{}'\n", input_path);
        return 1;
    }
    SourceFile& sf = *sf_opt;
    DiagnosticEngine diag(sf);

    // =========================================================================
    // Phase 1: Lexical Analysis
    // =========================================================================
    if (verbose) std::cerr << "=== Phase 1: Lexical Analysis ===\n";
    Lexer lexer(sf, diag);
    auto tokens = lexer.tokenize();

    if (lex_only) {
        for (const auto& tok : tokens)
            std::cout << std::format("{:3}:{:3}  {:20}  '{}'\n",
                tok.span.start.line, tok.span.start.column,
                tok.kind_name(), tok.value);
        std::cerr << diag.render();
        return diag.has_errors() ? 1 : 0;
    }
    if (verbose)
        std::cerr << std::format("  {} tokens\n", tokens.size() - 1);

    // =========================================================================
    // Phase 2: Parsing
    // =========================================================================
    if (verbose) std::cerr << "=== Phase 2: Parsing ===\n";
    Parser parser(tokens, diag);
    if (inspect_front_end) parser.enable_trace();
    Program prog = parser.parse();

    if (inspect_front_end) {
        inspect_frontend(tokens, prog, parser, diag);
        return 0; // Diagnostics are carried in the inspection response.
    }

    if (parse_only) {
        ASTCounter counter;
        prog.accept_all(counter);
        std::cout << std::format("AST: {} top-level statements\n", counter.n);
        std::cerr << diag.render();
        return diag.has_errors() ? 1 : 0;
    }
    if (verbose) {
        ASTCounter counter;
        prog.accept_all(counter);
        std::cerr << std::format("  {} top-level statements\n", counter.n);
    }

    // =========================================================================
    // Phase 3: Semantic Analysis
    // =========================================================================
    if (verbose) std::cerr << "=== Phase 3: Semantic Analysis ===\n";
    SemanticAnalyzer sem(diag);
    sem.analyze(prog);

    if (verbose)
        std::cerr << std::format("  {} roles, {} resources declared\n",
                                 sem.role_table().size(),
                                 sem.resource_table().size());

    if (semantic_only) {
        std::cout << std::format(
            "Semantic: {} roles, {} resources, {} error(s), {} warning(s)\n",
            sem.role_table().size(), sem.resource_table().size(),
            diag.error_count(), diag.warning_count());
        std::cerr << diag.render();
        return diag.has_errors() ? 1 : 0;
    }

    if (diag.has_errors()) {
        std::cerr << diag.render();
        return 1;
    }

    // =========================================================================
    // Phase 4: Typed IR Lowering
    // =========================================================================
    if (verbose) std::cerr << "=== Phase 4: Typed IR Lowering ===\n";
    IRLowering lowering;
    IRModule ir_mod = lowering.lower(prog, sem);

    if (verbose)
        std::cerr << std::format(
            "  {} rules, {} field rules, {} invariants\n",
            ir_mod.rules.size(), ir_mod.field_rules.size(),
            ir_mod.invariants.size());

    // =========================================================================
    // Phase 5: Pass Manager (IR verification)
    // =========================================================================
    if (verbose) std::cerr << "=== Phase 5: IR Verification ===\n";
    PassManager pm;
    pm.add_pass(make_verify_pass());
    auto pm_result = pm.run(ir_mod, diag, PassManagerConfig{true, verbose});
    if (!pm_result.ok) {
        std::cerr << diag.render();
        return 1;
    }

    if (ir_only) {
        std::string output;
        if (format == "ir" || format == "json")
            output = ir_mod.to_json();
        else {
            std::cerr << "error: --ir-only supports formats: ir, json\n";
            return 1;
        }
        if (output_path.empty()) std::cout << output;
        else {
            std::ofstream out(output_path);
            if (!out) { std::cerr << "error: cannot write output\n"; return 1; }
            out << output;
        }
        std::cerr << diag.render();
        return 0;
    }

    // =========================================================================
    // Phase 6: Policy Interaction Graph
    // =========================================================================
    if (verbose) std::cerr << "=== Phase 6: Policy Interaction Graph ===\n";
    PolicyGraph graph;
    graph.build(ir_mod);

    if (verbose)
        std::cerr << std::format("  {} nodes, {} edges\n",
                                 graph.nodes().size(), graph.edges().size());

    if (format == "graph") {
        std::string output = graph.to_json();
        if (output_path.empty()) std::cout << output;
        else {
            std::ofstream out(output_path);
            if (!out) { std::cerr << "error: cannot write output\n"; return 1; }
            out << output;
        }
        std::cerr << diag.render();
        return 0;
    }

    // =========================================================================
    // Phase 7: Static Security Analysis
    // =========================================================================
    std::vector<Finding> findings;
    if (!no_security) {
        if (verbose) std::cerr << "=== Phase 7: Static Security Analysis ===\n";
        SecurityAnalyzer analyzer;
        findings = analyzer.analyze(ir_mod, graph);

        if (verbose)
            std::cerr << std::format("  {} finding(s)\n", findings.size());

        if (format == "security") {
            std::string output = SecurityAnalyzer::render_json(findings);
            if (output_path.empty()) std::cout << output;
            else {
                std::ofstream out(output_path);
                if (!out) { std::cerr << "error: cannot write output\n"; return 1; }
                out << output;
            }
            std::cerr << SecurityAnalyzer::render(findings);
            std::cerr << diag.render();
            return 0;
        }

        if (!findings.empty())
            std::cerr << SecurityAnalyzer::render(findings);
    }

    // =========================================================================
    // Phase 8 (M6): IR Optimization
    // =========================================================================
    if (!no_optimize) {
        if (verbose) std::cerr << "=== Phase 8: IR Optimization ===\n";
        IROptimizer opt;
        DiagnosticEngine opt_diag;
        auto opt_result = opt.optimize(ir_mod, opt_diag);
        if (!opt_result.ok) {
            std::cerr << std::format("error: optimization failed: {}\n",
                                     opt_result.rejected_reason);
            std::cerr << diag.render();
            return 1;
        }
        if (verbose)
            std::cerr << std::format("  {} optimization(s) applied\n",
                                     opt_result.changes());
    }

    // =========================================================================
    // Phase 9 (M6): Bounded Verification
    // =========================================================================
    if (do_verify || format == "verify") {
        if (verbose) std::cerr << "=== Phase 9: Bounded Verification ===\n";
        BoundedVerifier verifier(ir_mod, graph);
        auto results = verifier.verify_all();
        std::ostringstream vout;
        vout << "{\n  \"verification_results\": [\n";
        bool first = true;
        for (const auto& r : results) {
            if (!first) vout << ",\n";
            vout << "  " << r.to_json();
            first = false;
        }
        vout << "\n  ]\n}\n";
        if (format == "verify") {
            if (output_path.empty()) std::cout << vout.str();
            else {
                std::ofstream out(output_path);
                if (!out) { std::cerr << "error: cannot write output\n"; return 1; }
                out << vout.str();
            }
            std::cerr << diag.render();
            return 0;
        }
        for (const auto& r : results)
            std::cerr << r.to_text();
    }

    // =========================================================================
    // Phase 10: Output
    // =========================================================================
    if (verbose) std::cerr << std::format("=== Phase 10: Output ({}) ===\n", format);

    if (format == "js" || format == "javascript") {
        BuildConfig build_cfg;
        build_cfg.compiler_version = "1.0.0";
        build_cfg.target           = "javascript-esm";
        build_cfg.optimized        = !no_optimize;
        build_cfg.debug_info       = true;
        build_cfg.timestamp        = now_iso8601();

        JSCodegenOptions js_opts;
        JSCodeGenerator gen(js_opts);
        auto arts = gen.generate(ir_mod, graph, findings, diag, build_cfg, input_path);

        if (!arts.ok) {
            std::cerr << "error: JavaScript code generation failed\n";
            std::cerr << diag.render();
            return 1;
        }

        if (!output_dir.empty()) {
            if (!gen.write_artifacts(arts, output_dir)) {
                std::cerr << std::format("error: cannot write artifacts to '{}'\n", output_dir);
                return 1;
            }
            if (verbose)
                std::cerr << std::format("  Artifacts written to {}/\n", output_dir);
        } else if (!output_path.empty()) {
            std::ofstream out(output_path);
            if (!out) {
                std::cerr << std::format("error: cannot write to '{}'\n", output_path);
                return 1;
            }
            out << arts.js_middleware;
        } else {
            std::cout << arts.js_middleware;
        }
        std::cerr << diag.render();
        return 0;
    }

    // JSON IR (default)
    std::string output;
    if (format == "ir" || format == "json") {
        output = ir_mod.to_json();
    } else {
        std::cerr << std::format("error: unknown format '{}'\n", format);
        return 1;
    }

    if (output_path.empty()) {
        std::cout << output;
    } else {
        std::ofstream out(output_path);
        if (!out) {
            std::cerr << std::format("error: cannot write to '{}'\n", output_path);
            return 1;
        }
        out << output;
        if (verbose)
            std::cerr << std::format("  Written to {}\n", output_path);
    }

    std::cerr << diag.render();
    return 0;
}
