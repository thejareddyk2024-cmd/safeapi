#pragma once
// safeapi/optimizer.hpp – Security-preserving IR optimizer.
// C++20 | SafeAPI compiler – Milestone 6
//
// Each transformation:
//   1. Runs IRVerifier before and after.
//   2. Records provenance (which rules were changed/removed and why).
//   3. Rejects the transformation if the post-IR fails verification.

#include "typed_ir.hpp"
#include "pass_manager.hpp"

#include <string>
#include <vector>

namespace safeapi {

// ===========================================================================
// Optimization record – tracks what each pass did
// ===========================================================================

enum class OptKind {
    ConstantFolded,         ///< condition literal reduced
    BoolSimplified,         ///< e.g. "true AND x" → "x"
    DuplicateRemoved,       ///< exact-duplicate rule eliminated
    DeadRuleRemoved,        ///< unreachable rule removed
    CommonCondExtracted,    ///< shared sub-condition factored out
    RuleReordered,          ///< deny-first ordering applied
    NoChange,               ///< pass applied; no changes needed
};

std::string_view opt_kind_name(OptKind k);

struct OptRecord {
    OptKind     kind;
    uint32_t    rule_id;        ///< affected rule (0 = module-level)
    std::string description;    ///< human-readable reason
    std::string before_json;    ///< snapshot before (for differential testing)
    std::string after_json;     ///< snapshot after
};

// ===========================================================================
// Optimization result
// ===========================================================================

struct OptResult {
    bool                    ok = true;
    std::vector<OptRecord>  records;
    std::string             rejected_reason; ///< set when a transform is rejected

    std::size_t changes() const {
        std::size_t n = 0;
        for (const auto& r : records)
            if (r.kind != OptKind::NoChange) ++n;
        return n;
    }

    std::string to_json() const;
};

// ===========================================================================
// Individual optimization passes (implement IPass interface)
// ===========================================================================

/// Fold constant literals in conditions (e.g. "true AND x" → "x").
std::unique_ptr<IPass> make_constant_fold_pass();

/// Simplify boolean tautologies and contradictions.
std::unique_ptr<IPass> make_bool_simplify_pass();

/// Remove exact-duplicate rules (same action/method/route/role/condition).
std::unique_ptr<IPass> make_dedup_pass();

/// Remove rules that are provably dead because an earlier DENY always
/// fires first (deny-overrides semantics are preserved).
std::unique_ptr<IPass> make_dead_rule_pass();

/// Reorder rules: DENY rules always appear before ALLOW rules for the same
/// route/method, matching SafeAPI's deny-overrides semantics.
std::unique_ptr<IPass> make_deny_first_pass();

// ===========================================================================
// Optimizer – runs passes in a safe pipeline
// ===========================================================================

class IROptimizer {
public:
    struct Config {
        bool constant_fold  = true;
        bool bool_simplify  = true;
        bool dedup          = true;
        bool dead_rule      = true;
        bool deny_first     = true;
        bool verbose        = false;

        Config() = default;  // explicit default ctor — fixes GCC14 brace-init in default args
    };

    explicit IROptimizer() : cfg_(Config{}) {}
    explicit IROptimizer(Config cfg) : cfg_(cfg) {}

    /// Run the optimization pipeline on a module.
    /// Verifies before and after each pass.
    /// Returns the optimization result and modifies mod in place if ok.
    OptResult optimize(IRModule& mod, DiagnosticEngine& diag) const;

private:
    Config cfg_;

    // Safety wrapper: run a pass, verify after, reject if broken
    bool run_safe(IPass& pass, IRModule& mod, DiagnosticEngine& diag,
                  OptResult& result) const;
};

} // namespace safeapi
