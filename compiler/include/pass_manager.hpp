#pragma once
// safeapi/pass_manager.hpp – Compiler pass manager.
// C++20 | SafeAPI compiler – Milestone 5

#include "typed_ir.hpp"
#include "diagnostic.hpp"

#include <functional>
#include <string>
#include <vector>

namespace safeapi {

// ===========================================================================
// PassResult
// ===========================================================================

struct PassResult {
    bool        ok      = true;
    std::string pass_name;

    void fail(const std::string& reason) {
        ok = false;
        fail_reason = reason;
    }

    const std::string& reason() const { return fail_reason; }

private:
    std::string fail_reason;
};

// ===========================================================================
// IPass – abstract compiler pass
// ===========================================================================

struct IPass {
    virtual ~IPass() = default;
    virtual std::string_view name() const = 0;
    virtual PassResult       run(IRModule& mod, DiagnosticEngine& diag) = 0;
};

// ===========================================================================
// PassManager configuration (must be outside PassManager for GCC compatibility)
// ===========================================================================

struct PassManagerConfig {
    bool stop_on_first_error = true;
    bool verbose             = false;
};

// ===========================================================================
// PassManager
// ===========================================================================

class PassManager {
public:
    using RunConfig  = PassManagerConfig;

    /// Register a pass. Passes run in registration order.
    void add_pass(std::unique_ptr<IPass> pass);

    struct RunResult {
        bool                     ok = true;
        std::vector<PassResult>  results;
        std::size_t              passes_run = 0;
    };

    /// Run all passes with configuration.
    RunResult run(IRModule& mod, DiagnosticEngine& diag,
                  const RunConfig& cfg) const;

    /// Run all passes with default configuration.
    RunResult run(IRModule& mod, DiagnosticEngine& diag) const {
        return run(mod, diag, RunConfig{});
    }

private:
    std::vector<std::unique_ptr<IPass>> passes_;
};

// ===========================================================================
// Built-in passes
// ===========================================================================

/// Verifies the IR module for structural consistency.
std::unique_ptr<IPass> make_verify_pass();

} // namespace safeapi
