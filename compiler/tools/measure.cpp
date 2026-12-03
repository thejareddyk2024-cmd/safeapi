#include "source_file.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"
#include "typed_ir.hpp"
#include "policy_graph.hpp"
#include "security_analyzer.hpp"
#include "interpreter.hpp"
#include "optimizer.hpp"
#include "js_codegen.hpp"
#include <chrono>
#include <iostream>
#include <map>
using namespace safeapi;
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        auto loaded = SourceFile::load(argv[1]);
        if (!loaded) return 1;
        const auto& sf = *loaded;
        DiagnosticEngine diag(sf);
        std::map<std::string, double> times;
        auto measure = [&](const std::string& name, auto fn) {
            auto start = std::chrono::steady_clock::now();
            auto result = fn();
            times[name] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            return result;
        };
        auto tokens = measure("lex_ms", [&] { Lexer lex(sf, diag); return lex.tokenize(); });
        auto program = measure("parse_ms", [&] { Parser parser(tokens, diag); return parser.parse(); });
        SemanticAnalyzer sem(diag);
        measure("semantic_ms", [&] { sem.analyze(program); return 0; });
        if (diag.has_errors()) { std::cerr << diag.render(); return 1; }
        auto ir = measure("lower_ms", [&] { IRLowering lower; return lower.lower(program, sem); });
        auto valid = IRVerifier().verify(ir);
        if (!valid.ok) return 1;
        PolicyGraph graph;
        measure("graph_ms", [&] { graph.build(ir); return 0; });
        SecurityAnalyzer analyzer;
        auto findings = measure("analysis_ms", [&] { return analyzer.analyze(ir, graph); });
        BoundedVerifier verifier(ir, graph);
        auto verification = measure("verification_ms", [&] { return verifier.verify_all(); });
        const auto before = ir.to_json().size();
        IROptimizer optimizer;
        auto opt = measure("optimization_ms", [&] { return optimizer.optimize(ir, diag); });
        if (!opt.ok) return 1;
        BuildConfig cfg; cfg.timestamp = "fixed-benchmark";
        JSCodeGenerator gen;
        auto arts = measure("codegen_ms", [&] { return gen.generate(ir, graph, findings, diag, cfg, argv[1]); });
        if (!arts.ok) return 1;
        std::size_t states = 0;
        for (const auto& r : verification) states += r.inputs_explored;
        std::cout << "{\"timings\":{";
        bool first = true;
        for (const auto& [key, value] : times) { if (!first) std::cout << ','; first = false; std::cout << '\"' << key << "\":" << value; }
        std::cout << "},\"ir_before_bytes\":" << before << ",\"ir_after_bytes\":" << ir.to_json().size()
                  << ",\"js_bytes\":" << arts.js_middleware.size() << ",\"explored_inputs_sum\":" << states
                  << ",\"nodes\":" << graph.nodes().size() << ",\"edges\":" << graph.edges().size() << "}\n";
    } catch (const std::exception& e) { std::cerr << e.what(); return 1; }
}
