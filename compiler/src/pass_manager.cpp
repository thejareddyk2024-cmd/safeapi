// safeapi/pass_manager.cpp – Pass manager implementation.
// C++20 | SafeAPI compiler – Milestone 5

#include "pass_manager.hpp"
#include <format>
#include <iostream>

namespace safeapi {

void PassManager::add_pass(std::unique_ptr<IPass> pass) {
    passes_.push_back(std::move(pass));
}

PassManager::RunResult PassManager::run(IRModule& mod,
                                         DiagnosticEngine& diag,
                                         const RunConfig& cfg) const {
    RunResult result;
    for (const auto& pass : passes_) {
        if (cfg.verbose) {
            std::cerr << std::format("  [pass] running '{}'\n", pass->name());
        }
        PassResult pr = pass->run(mod, diag);
        pr.pass_name = std::string(pass->name());
        result.passes_run++;
        result.results.push_back(pr);

        if (!pr.ok) {
            result.ok = false;
            if (cfg.verbose) {
                std::cerr << std::format("  [pass] '{}' FAILED: {}\n",
                                         pass->name(), pr.reason());
            }
            if (cfg.stop_on_first_error) break;
        } else if (cfg.verbose) {
            std::cerr << std::format("  [pass] '{}' OK\n", pass->name());
        }
    }
    return result;
}

// ===========================================================================
// Built-in: IR verify pass
// ===========================================================================

namespace {

struct VerifyPass : IPass {
    std::string_view name() const override { return "ir-verify"; }

    PassResult run(IRModule& mod, DiagnosticEngine& diag) override {
        IRVerifier verifier;
        IRVerifyResult vr = verifier.verify(mod);

        PassResult pr;
        for (const auto& err : vr.errors) {
            diag.error({}, err);
            pr.ok = false;
        }
        for (const auto& w : vr.warnings) {
            diag.warning({}, w);
        }
        if (!pr.ok) pr.fail("IR verification failed");
        return pr;
    }
};

} // anonymous namespace

std::unique_ptr<IPass> make_verify_pass() {
    return std::make_unique<VerifyPass>();
}

} // namespace safeapi
