#include "source_file.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"
#include "typed_ir.hpp"
#include "policy_graph.hpp"
#include "interpreter.hpp"
#include "optimizer.hpp"
#include "js_codegen.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
using namespace safeapi;
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path out(argv[1]);
    std::filesystem::create_directories(out);
    std::mt19937 rng(20261019);
    const std::vector<std::string> atoms = {"resource.ownerId == request.user.id", "resource.score < 2", "resource.score >= 10", "resource.missing == resource.absent", "resource.missing != 1", "true", "false", "resource.score == 2"};
    std::string source = "VERSION \"1.0\"\nROLE user\n";
    for (int i = 0; i < 64; ++i) {
        std::string expr = "(" + atoms[rng() % atoms.size()] + ") " + (rng() % 2 ? "AND" : "OR") + " (" + atoms[rng() % atoms.size()] + ")";
        auto rule = "ALLOW GET /r" + std::to_string(i) + " ROLE user IF " + expr + "\n";
        source += rule + rule; // Exercise duplicate elimination as well as expression folding.
    }
    std::ofstream(out / "source.safe") << source;
    auto sf = SourceFile::from_string(source, "seeded.safe");
    DiagnosticEngine diag(sf); Lexer lex(sf, diag); Parser parser(lex.tokenize(), diag); auto program = parser.parse();
    SemanticAnalyzer sem(diag); sem.analyze(program);
    if (diag.has_errors()) { std::cerr << diag.render(); return 1; }
    IRLowering lower; auto ir = lower.lower(program, sem);
    std::vector<RequestContext> contexts;
    std::vector<bool> expected;
    ReferenceInterpreter before(ir);
    for (int i = 0; i < 64; ++i) for (const auto& score : {"", "0", "2", "10", "-1", "1.5", "12oops", "   "}) {
        RequestContext ctx;
        ctx.method = HttpMethod::GET; ctx.route = "/r" + std::to_string(i); ctx.role = "user"; ctx.user_id = "alice";
        ctx.resource_attrs["ownerId"] = i % 2 ? "alice" : "bob";
        if (*score) ctx.resource_attrs["score"] = score;
        contexts.push_back(ctx); expected.push_back(before.evaluate(ctx).decision == AuthDecision::Allow);
    }
    IROptimizer optimizer; if (!optimizer.optimize(ir, diag).ok) return 1;
    ReferenceInterpreter after(ir);
    PolicyGraph graph; graph.build(ir); BuildConfig cfg;
    auto arts = JSCodeGenerator().generate(ir, graph, {}, diag, cfg, "seeded.safe");
    if (!arts.ok) return 1;
    std::ofstream(out / "generated.cjs") << arts.js_middleware;
    std::ofstream json(out / "cases.json"); json << '[';
    for (std::size_t i = 0; i < contexts.size(); ++i) {
        const auto& ctx = contexts[i];
        if ((after.evaluate(ctx).decision == AuthDecision::Allow) != expected[i]) { std::cerr << "Optimizer changed decision " << i; return 1; }
        if (i) json << ',';
        json << "{\"expected\":" << (expected[i] ? "true" : "false") << ",\"ctx\":{\"method\":\"GET\",\"path\":" << std::quoted(ctx.route)
             << ",\"role\":\"user\",\"userId\":\"alice\",\"authenticated\":true,\"attrs\":{},\"params\":{},\"resource\":{";
        bool first = true;
        for (const auto& [key, value] : ctx.resource_attrs) { if (!first) json << ','; first = false; json << std::quoted(key) << ':' << std::quoted(value); }
        json << "}}}";
    }
    json << ']'; std::cout << contexts.size() << " reference/optimized cases generated\n";
}
